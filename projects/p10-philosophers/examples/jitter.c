// 読む順番: 前 docs/philo_basics.md の 4 節 → このファイル → 次 run_observe.sh
// 使う: nanosleep・clock_gettime（POSIX）
// 500 µs 眠るのを 5000 回くり返し、実際に眠った時間（µs）の分布を書く。哲学者の sleep_ms の 1 回分の遅れにあたる。
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static long long now_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (long long)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int compare(const void *a, const void *b) {
  long long x = *(const long long *)a, y = *(const long long *)b;
  return (x > y) - (x < y);
}

int main(void) {
  enum { N = 5000 };
  static long long samples[N];
  struct timespec request = {0, 500 * 1000};
  for (int i = 0; i < N; i++) {
    long long before = now_us();
    nanosleep(&request, NULL);
    samples[i] = now_us() - before;
  }
  qsort(samples, N, sizeof samples[0], compare);
  printf("500 µs を頼んで実際に眠った時間（%d 回）: 最小 %lld、中央 %lld、99%% %lld、99.9%% %lld、最大 %lld µs\n", N,
         samples[0], samples[N / 2], samples[N * 99 / 100], samples[N * 999 / 1000], samples[N - 1]);
  return 0;
}
