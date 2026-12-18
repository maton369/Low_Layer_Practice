// 読む順番 4/6
//   前に読む: src/table.c
//   次に読む: src/monitor.c
//   このファイルが使う: pthread_mutex_lock・unlock、src/clock.c・table.c
//   このファイルを使う: src/main.c（pthread_create で、哲学者ごとのスレッドとして起動する）
//
// 哲学者 1 人のスレッド: 考える → フォークを 2 本取る → 食べる → 置く → 眠る、を止まるまで繰り返す。
#define _POSIX_C_SOURCE 200809L
#include "philo.h"

static int eat(struct philosopher *p) {
  // フォークを 2 本取って食べ、"is sleeping" を書いてから置く。止まっていたら −1。
  //
  // 例: 哲学者 3（first m0、second m2）、時刻 400
  //   lock(m0) → "400 3 has taken a fork" → lock(m2) → "400 3 has taken a fork"
  //   last_meal = 400（meal_lock の中で）→ "400 3 is eating" → 200 ms 眠る → "600 3 is sleeping" → unlock(m2)、unlock(m0)
  //
  // "is sleeping" をフォークを置く前に書く理由: 置いてから書くと、その間に隣がフォークを取って "is eating" を書き、
  // ログの上では 2 人が同時に食べているように見える（実際には重なっていなくても）。ログを正しさの証拠として
  // 読めるように（tests/check_log.py）、「置いた」より前に「食べ終えた」を書く
  // 【観測（置いてから書く版では、5 つのテストが「隣どうしが同時に食べている」で失敗した）】。
  struct table *t = p->table;
  pthread_mutex_lock(p->first);
  if (announce(p, "has taken a fork") != 0) {
    pthread_mutex_unlock(p->first);
    return -1;
  }
  // 1 人だけのとき: 2 本目は 1 本目と同じフォークなので、取ろうとすると自分を永久に待つ（mutex は再入できない）。
  // 取らずに、死ぬまで待つ（見張りが死を書いて止める）。
  if (p->first == p->second) {
    sleep_ms(t, t->time_to_die * 2);
    pthread_mutex_unlock(p->first);
    return -1;
  }
  pthread_mutex_lock(p->second);
  if (announce(p, "has taken a fork") != 0) {
    pthread_mutex_unlock(p->second);
    pthread_mutex_unlock(p->first);
    return -1;
  }
  // 食べ始めの時刻を記録する。見張りが同時に読むので、meal_lock で守る（守らないと TSan がデータ競合を報告する。
  // docs/philo_basics.md 5 節）。「食べ始め」で記録するのは、死の判定が「食べ始めから time_to_die」だから。
  pthread_mutex_lock(&p->meal_lock);
  p->last_meal = elapsed_ms(t);
  pthread_mutex_unlock(&p->meal_lock);
  int result = announce(p, "is eating");
  if (result == 0) sleep_ms(t, t->time_to_eat);
  if (result == 0) result = announce(p, "is sleeping");
  // 食べた回数は、"is sleeping" を書けた後に増やす。先に増やすと、見張りが「全員食べた」と判断して止め、
  // 最後の 1 人の "is sleeping" が書かれない（ログの上では 1 回足りなく見える）
  // 【観測（先に増やした版では、50 人・3 回のテストで 2 人が 2 回に見えた）】。
  if (result == 0) {
    pthread_mutex_lock(&p->meal_lock);
    p->meals++;
    pthread_mutex_unlock(&p->meal_lock);
  }
  pthread_mutex_unlock(p->second);
  pthread_mutex_unlock(p->first);
  return result;
}

void *philosopher_main(void *arg) {
  // スレッドの入口。止まるまで、食べる・眠る・考えるを繰り返す。
  struct philosopher *p = arg;
  struct table *t = p->table;
  // 偶数番は、最初に食べる時間の半分だけ遅れて始める。全員が同時に 1 本目を取りに行くと、隣どうしで取り合い、
  // 半分の人しか食べられない時間ができる。ずらしておけば、奇数番が先に食べ、偶数番がその後に続く。
  if (p->id % 2 == 0) sleep_ms(t, t->time_to_eat / 2);
  for (;;) {
    if (eat(p) != 0) break;
    sleep_ms(t, t->time_to_sleep);
    if (announce(p, "is thinking") != 0) break;
    // 人数が奇数のとき: 誰か 1 人はいつも、食べ終えたばかりの隣の後を待つことになる。考える時間を少し取って、
    // 食べ終えた人がすぐにまたフォークを取ってしまう（隣が飢える）のを防ぐ。
    //   例: 5 人、食べる 200、眠る 200 → 考える 2 × 200 − 200 = 200 ms のうち、半分だけ待つ
    if (t->count % 2 == 1) {
      int64_t think = t->time_to_eat * 2 - t->time_to_sleep;
      if (think > 0) sleep_ms(t, think / 2);
    }
  }
  return NULL;
}
