// 確保と解放の速さと、64 個に 1 個だけ残したときのメモリ（RSS）を測る。LD_PRELOAD の有無で比べる。
// 使い方: ./bench <スレッド数>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static long rss_kib(void) {
  // /proc/self/statm の 2 つ目の値（使っているページの数）× 4 KiB。
  FILE *f = fopen("/proc/self/statm", "r");
  long pages = 0, resident = 0;
  if (f && fscanf(f, "%ld %ld", &pages, &resident) != 2) resident = 0;
  if (f) fclose(f);
  return resident * 4;
}

static void *churn(void *arg) {
  // 1 スレッドあたり 50 万回: 大きさ 1〜512 のランダムな確保と、ランダムな解放を混ぜる。
  unsigned seed = (unsigned)(size_t)arg;
  void *slots[1024] = {0};
  for (int i = 0; i < 500000; i++) {
    int k = (int)(rand_r(&seed) % 1024);
    free(slots[k]);
    slots[k] = malloc(1 + rand_r(&seed) % 512);
  }
  for (int k = 0; k < 1024; k++) free(slots[k]);
  return NULL;
}

int main(int argc, char **argv) {
  int threads = argc > 1 ? atoi(argv[1]) : 1;
  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);
  pthread_t th[16];
  for (int i = 0; i < threads; i++) pthread_create(&th[i], NULL, churn, (void *)(size_t)(i + 1));
  for (int i = 0; i < threads; i++) pthread_join(th[i], NULL);
  clock_gettime(CLOCK_MONOTONIC, &t1);
  double sec = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
  printf("スレッド %d × 50 万回: %.2f 秒\n", threads, sec);

  // 断片化: 64 バイトを 20 万個確保し、64 個に 1 個だけ残して解放する（01-7 の Investigate と同じ形）。
  static void *keep[200000];
  long before = rss_kib();
  for (int i = 0; i < 200000; i++) keep[i] = malloc(64);
  long full = rss_kib();
  for (int i = 0; i < 200000; i++)
    if (i % 64 != 0) free(keep[i]);
  long after = rss_kib();
  printf("RSS: 確保前 %ld KiB、20 万個の確保後 %ld KiB、63/64 を解放した後 %ld KiB\n", before, full, after);
  return 0;
}
