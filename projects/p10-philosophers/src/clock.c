// 読む順番 2/6
//   前に読む: src/philo.h
//   次に読む: src/table.c
//   このファイルが使う: clock_gettime・usleep（POSIX）
//   このファイルを使う: src/table.c・philosopher.c・monitor.c
//
// 時間。使う時計は CLOCK_MONOTONIC（巻き戻らない。p23）。
// 短く眠るのは nanosleep。usleep は POSIX 2008 で規格から外れた（-std=c17 と _POSIX_C_SOURCE 200809L では宣言されない）。
#define _POSIX_C_SOURCE 200809L
#include <time.h>

#include "philo.h"

int64_t now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void nap_us(long microseconds) {
  // microseconds（1 秒未満）だけ眠る。カーネルのタイマーで起こされるので、実際にはそれより長くなる（4 節の観測）。
  struct timespec ts = {0, microseconds * 1000};
  nanosleep(&ts, NULL);
}

int64_t elapsed_ms(const struct table *t) {
  // 開始からの ms（出力の 1 列目）。例: start 1000000、今 1000210 → 210
  return now_ms() - t->start;
}

void sleep_ms(struct table *t, int64_t duration) {
  // duration ms 眠る。ただし、止まったら（誰かが死んだら）すぐ戻る。
  // 1 回で duration だけ眠る形にしない理由は 2 つ:
  //   1. 眠る関数は「少なくとも」その時間眠り、起きるのはスケジューラーしだいで遅れる。長く 1 回眠ると、遅れがそのまま
  //      残る（docs/philo_basics.md 4 節の観測）。短く刻んで、毎回「終わりの時刻」と比べれば、遅れは最後の 1 回分になる
  //   2. 眠っている間に誰かが死んだら、早く終わりたい
  //
  //   例: duration 200、開始 1000 ms
  //   回 | 今      | 残り   | する事
  //   1  | 1000    | 200    | nap_us(500)
  //   …  | …       | …      | …
  //   n  | 1200    | 0      | 終わり
  int64_t end = now_ms() + duration;
  while (now_ms() < end) {
    if (is_stopped(t)) return;
    nap_us(500);
  }
}
