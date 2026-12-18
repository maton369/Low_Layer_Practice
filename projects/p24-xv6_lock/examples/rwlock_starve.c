// 読む順番: 前 contention.c → このファイル → 次 run_observe.sh
// 使う: pthread_rwlock（POSIX）、pthread_rwlockattr_setkind_np（glibc の拡張）
// 3 つの読むスレッドが、読みのロックを交代で途切れなく持ち続ける。書くスレッドが書きのロックを取るまでの時間を測る。
// glibc の既定（読む人を優先）と、書く人を優先する設定で比べる。xv6 の課題の読み書きロックは、書く人を優先する。
#define _GNU_SOURCE
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>

static pthread_rwlock_t g_lock;
static atomic_int g_stop;

static double now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static void *reader(void *arg) {
  (void)arg;
  while (!atomic_load(&g_stop)) {
    pthread_rwlock_rdlock(&g_lock);
    for (volatile int i = 0; i < 2000; i++) {  // 少し読む仕事
    }
    pthread_rwlock_unlock(&g_lock);
  }
  return NULL;
}

static void run(const char *label, int kind) {
  pthread_rwlockattr_t attr;
  pthread_rwlockattr_init(&attr);
  pthread_rwlockattr_setkind_np(&attr, kind);
  pthread_rwlock_init(&g_lock, &attr);
  atomic_store(&g_stop, 0);
  pthread_t readers[3];
  for (int i = 0; i < 3; i++) pthread_create(&readers[i], NULL, reader, NULL);
  struct timespec settle = {0, 100 * 1000 * 1000};
  nanosleep(&settle, NULL);  // 読む人たちが回り始めるのを待つ
  double start = now_ms();
  // 書く人は 2 秒まで待つ（読む人を優先する設定では、いつまでも取れないことがある）
  struct timespec deadline;
  clock_gettime(CLOCK_REALTIME, &deadline);
  deadline.tv_sec += 2;
  int r = pthread_rwlock_timedwrlock(&g_lock, &deadline);
  double waited = now_ms() - start;
  if (r == 0) pthread_rwlock_unlock(&g_lock);
  atomic_store(&g_stop, 1);
  for (int i = 0; i < 3; i++) pthread_join(readers[i], NULL);
  printf("%-34s 書く人が待った時間 %8.2f ms（%s）\n", label, waited, r == 0 ? "取れた" : "2 秒で取れなかった");
  pthread_rwlock_destroy(&g_lock);
}

int main(void) {
  for (int round = 1; round <= 3; round++) {
    run("既定（PREFER_READER）", PTHREAD_RWLOCK_PREFER_READER_NP);
    run("PREFER_WRITER_NONRECURSIVE", PTHREAD_RWLOCK_PREFER_WRITER_NONRECURSIVE_NP);
  }
  return 0;
}
