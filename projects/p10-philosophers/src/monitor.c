// 読む順番 5/6
//   前に読む: src/philosopher.c
//   次に読む: src/main.c
//   このファイルが使う: src/clock.c・table.c
//   このファイルを使う: src/main.c（メインのスレッドが、哲学者を起動した後にこれを呼ぶ）
//
// 見張り: 1 ms ごとに全員の last_meal を見て、time_to_die を過ぎた人がいれば「死んだ」を書いて止める。
// 全員が must_eat 回食べたら、何も書かずに止める。
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>

#include "philo.h"

static void stop(struct table *t, struct philosopher *dead) {
  // 止める。dead があれば、「死んだ」を書くのと stopped = 1 を、同じ print_lock の中で行う。
  // 分けると、書いた後・止める前に、ほかの哲学者が 1 行書けてしまう（仕様: 死んだ後は何も書かない）。
  pthread_mutex_lock(&t->print_lock);
  if (dead != NULL && !t->stopped) printf("%lld %d died\n", (long long)elapsed_ms(t), dead->id);
  t->stopped = 1;
  pthread_mutex_unlock(&t->print_lock);
}

void monitor(struct table *t) {
  // 例: 4 人、time_to_die 310、食べる 200、眠る 100。哲学者 4 は、偶数なので 100 ms 遅れて始め、隣が食べ終える 200 ms まで
  //     待ち、200 ms 食べて 400 ms に置く…という具合に回るが、どこかで 310 ms を超える人が出る
  //   見張りの 1 回 | 哲学者 k の last_meal | 今   | 判定
  //   …           | 0                     | 311  | 311 − 0 > 310 → "311 k died"、止める
  for (;;) {
    int all_full = t->must_eat > 0;
    for (int i = 0; i < t->count; i++) {
      struct philosopher *p = &t->philosophers[i];
      pthread_mutex_lock(&p->meal_lock);
      int64_t since = elapsed_ms(t) - p->last_meal;
      int meals = p->meals;
      pthread_mutex_unlock(&p->meal_lock);
      if (since > t->time_to_die) {
        stop(t, p);
        return;
      }
      if (meals < t->must_eat) all_full = 0;
    }
    if (all_full) {
      stop(t, NULL);
      return;
    }
    // 1 ms より細かく見ても、出力の時刻は ms 単位なので意味がない。粗くすると、死の表示が遅れる（仕様は 10 ms 以内）。
    nap_us(1000);
  }
}
