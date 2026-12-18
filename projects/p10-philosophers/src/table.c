// 読む順番 3/6
//   前に読む: src/clock.c
//   次に読む: src/philosopher.c
//   このファイルが使う: pthread_mutex_*（POSIX スレッド）、malloc
//   このファイルを使う: src/main.c、src/philosopher.c、src/monitor.c
//
// 食卓の準備と片付け、1 行の出力。
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>

#include "philo.h"

static int parse_positive(const char *text, int64_t *out) {
  // 1 以上の 10 進の整数を読む。数字以外・0・負・大きすぎる値は −1。
  //   例: "200" → 200、"20x" → −1、"0" → −1
  int64_t value = 0;
  if (*text == '\0') return -1;
  for (; *text != '\0'; text++) {
    if (*text < '0' || *text > '9') return -1;
    value = value * 10 + (*text - '0');
    if (value > 1000000000) return -1;
  }
  if (value == 0) return -1;
  *out = value;
  return 0;
}

int table_init(struct table *t, int argc, char **argv) {
  // 引数を読み、mutex と哲学者を用意する。成功で 0。
  //
  // 例: philo 3 800 200 200
  //   forks          [m0] [m1] [m2]
  //   哲学者 1      左 m0、右 m1 → first m0、second m1
  //   哲学者 2      左 m1、右 m2 → first m1、second m2
  //   哲学者 3      左 m2、右 m0 → first m0（番号の小さい方）、second m2   ← ここだけ逆になり、輪が切れる
  int64_t values[5] = {0, 0, 0, 0, -1};
  if (argc != 5 && argc != 6) return -1;
  for (int i = 1; i < argc; i++)
    if (parse_positive(argv[i], &values[i - 1]) != 0) return -1;
  if (values[0] > 1000) return -1;  // スレッドを作りすぎない
  t->count = (int)values[0];
  t->time_to_die = values[1];
  t->time_to_eat = values[2];
  t->time_to_sleep = values[3];
  t->must_eat = (int)values[4];
  t->stopped = 0;
  t->forks = calloc((size_t)t->count, sizeof *t->forks);
  t->philosophers = calloc((size_t)t->count, sizeof *t->philosophers);
  if (t->forks == NULL || t->philosophers == NULL) return -1;
  pthread_mutex_init(&t->print_lock, NULL);
  for (int i = 0; i < t->count; i++) pthread_mutex_init(&t->forks[i], NULL);
  for (int i = 0; i < t->count; i++) {
    struct philosopher *p = &t->philosophers[i];
    int left = i, right = (i + 1) % t->count;
    p->id = i + 1;
    // 番号の小さいフォークを先に取る（資源に順番を付ける）。全員が同じ順番で取れば、待ちグラフに輪ができない
    // （01-6。docs/philo_basics.md 2 節）。1 人だけのときは left = right = 0 で、同じフォークになる。
    p->first = &t->forks[left < right ? left : right];
    p->second = &t->forks[left < right ? right : left];
    pthread_mutex_init(&p->meal_lock, NULL);
    p->last_meal = 0;
    p->meals = 0;
    p->table = t;
  }
  return 0;
}

void table_destroy(struct table *t) {
  for (int i = 0; i < t->count; i++) {
    pthread_mutex_destroy(&t->forks[i]);
    pthread_mutex_destroy(&t->philosophers[i].meal_lock);
  }
  pthread_mutex_destroy(&t->print_lock);
  free(t->forks);
  free(t->philosophers);
}

int is_stopped(struct table *t) {
  pthread_mutex_lock(&t->print_lock);
  int stopped = t->stopped;
  pthread_mutex_unlock(&t->print_lock);
  return stopped;
}

int announce(struct philosopher *p, const char *what) {
  // "時刻 番号 状態" を 1 行書く。止まっていたら書かずに −1（呼び出し元はそこで終わる）。
  // 時刻は、print_lock を取った後に測る。取る前に測ると、待っている間に別のスレッドが後の時刻を先に書き、
  // 出力の時刻が逆順になりうる（tests の「時刻が減らない」）。
  //   例: 開始から 200 ms、哲学者 2 が食べ始める → "200 2 is eating"
  pthread_mutex_lock(&p->table->print_lock);
  if (p->table->stopped) {
    pthread_mutex_unlock(&p->table->print_lock);
    return -1;
  }
  printf("%lld %d %s\n", (long long)elapsed_ms(p->table), p->id, what);
  pthread_mutex_unlock(&p->table->print_lock);
  return 0;
}
