// 読む順番: 前 docs/pool_basics.md の 4 節 → このファイル → 次 run_observe.sh
// 使う: include/thread_pool.h、pthread_create（比べるため）
//
//   bench spawn N     仕事ごとにスレッドを作って join する（N 個）
//   bench pool N      4 つのワーカーのプールに N 個入れる
//   bench backpressure CAPACITY
//                     1 つのワーカー（仕事ごとに 1 µs ほど遅い）に、200,000 個の仕事（それぞれ 1 KiB の荷物を持つ）を
//                     速く投入し、終わったときの最大の RSS（物理メモリの使用量）を書く
//   bench futex N     4 つのワーカーに N 個（strace -c で futex の回数を数えるため）
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

#include "thread_pool.h"

static atomic_long g_done;

static void tiny(void *arg) {
  (void)arg;
  atomic_fetch_add(&g_done, 1);
}

static void *tiny_thread(void *arg) {
  tiny(arg);
  return NULL;
}

static void slow_with_payload(void *arg) {
  struct timespec ts = {0, 1000};
  nanosleep(&ts, NULL);
  free(arg);
  atomic_fetch_add(&g_done, 1);
}

static double now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  long n = atol(argv[2]);
  double start = now_ms();
  if (strcmp(argv[1], "spawn") == 0) {
    for (long i = 0; i < n; i++) {
      pthread_t t;
      pthread_create(&t, NULL, tiny_thread, NULL);
      pthread_join(t, NULL);
    }
  } else if (strcmp(argv[1], "pool") == 0 || strcmp(argv[1], "futex") == 0) {
    struct pool *pool = pool_create(4, 64);
    for (long i = 0; i < n; i++) pool_submit(pool, tiny, NULL);
    pool_destroy(pool);
  } else if (strcmp(argv[1], "backpressure") == 0) {
    struct pool *pool = pool_create(1, (int)n);
    for (long i = 0; i < 200000; i++) {
      char *payload = malloc(1024);
      memset(payload, 1, 1024);  // 触って、物理ページを対応させる（p18）
      pool_submit(pool, slow_with_payload, payload);
    }
    pool_destroy(pool);
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
    printf("列の上限 %8ld: 最大の RSS %6ld MiB、%.0f ms\n", n, usage.ru_maxrss / 1024, now_ms() - start);
    return 0;
  }
  printf("%-6s %6ld 個: %8.1f ms（実行 %ld 個）\n", argv[1], n, now_ms() - start, atomic_load(&g_done));
  return 0;
}
