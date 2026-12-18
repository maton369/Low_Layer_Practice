// 読む順番: 前 docs/lock_basics.md の 1 節 → このファイル → 次 rwlock_starve.c
// 使う: pthread（POSIX スレッド）、C11 の _Atomic
// 4 つのスレッドが、それぞれ 2,000,000 回「数を 1 足す」。足し方を 4 通りに変えて、時間を比べる。
//   mutex      1 つの数を 1 つの mutex で守る（xv6 の元の kmem と同じ形）
//   atomic     1 つの数を atomic の fetch_add で足す（ロックはないが、キャッシュラインを取り合う）
//   per-thread スレッドごとの数（64 バイトずつ離す）。最後に足し合わせる（per-CPU の kmem と同じ考え方）
//   false      スレッドごとの数だが、同じキャッシュラインに並べる（偽共有）
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { THREADS = 4, ROUNDS = 2000000 };

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static long g_shared;
static atomic_long g_atomic;
static struct { long value; char pad[56]; } g_padded[THREADS];  // 64 バイトずつ離す
static volatile long g_packed[THREADS];                           // 8 バイトずつ並ぶ（同じ 64 バイトに入る）
static const char *g_mode;

static void *worker(void *arg) {
  long id = (long)arg;
  for (int i = 0; i < ROUNDS; i++) {
    if (strcmp(g_mode, "mutex") == 0) {
      pthread_mutex_lock(&g_lock);
      g_shared++;
      pthread_mutex_unlock(&g_lock);
    } else if (strcmp(g_mode, "atomic") == 0) {
      atomic_fetch_add_explicit(&g_atomic, 1, memory_order_relaxed);
    } else if (strcmp(g_mode, "per-thread") == 0) {
      g_padded[id].value++;
      __asm__ volatile("" ::: "memory");  // ループをまとめて 1 回の足し算にしないよう、毎回メモリに書かせる
    } else {
      g_packed[id]++;
    }
  }
  return NULL;
}

int main(void) {
  const char *modes[] = {"mutex", "atomic", "per-thread", "false"};
  for (int m = 0; m < 4; m++) {
    g_mode = modes[m];
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    pthread_t threads[THREADS];
    for (long t = 0; t < THREADS; t++) pthread_create(&threads[t], NULL, worker, (void *)t);
    for (int t = 0; t < THREADS; t++) pthread_join(threads[t], NULL);
    clock_gettime(CLOCK_MONOTONIC, &end);
    double ms = (end.tv_sec - start.tv_sec) * 1e3 + (end.tv_nsec - start.tv_nsec) / 1e6;
    printf("%-10s %8.1f ms\n", g_mode, ms);
  }
  return 0;
}
