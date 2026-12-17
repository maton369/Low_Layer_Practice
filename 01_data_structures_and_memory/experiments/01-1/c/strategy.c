// 01-1 Step 3: 伸ばし方（2 倍か、一定量か）で、n 個の追加にかかる時間とコピー量がどう変わるかを測る。
//
// copy 版: 新しい領域を malloc し、memcpy で移し、古い領域を free する（教科書どおりの動的配列）。
// realloc 版: realloc に任せる。glibc は大きな領域を mmap で確保し、realloc で mremap を使うことがあるので、
//             コピーせずにページの対応だけを付け替えられる場合がある（推測。strace で確かめる）。
#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_s(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

// grow(cap) は次の容量を返す。
static size_t twice(size_t cap) { return cap ? cap * 2 : 8; }
static size_t plus4k(size_t cap) { return cap + 4096; }

static void run(const char *name, size_t n, size_t (*grow)(size_t), int use_realloc) {
  int64_t *data = NULL;
  size_t len = 0, cap = 0, grows = 0, copied = 0;
  double t0 = now_s();
  for (size_t i = 0; i < n; i++) {
    if (len == cap) {
      size_t ncap = grow(cap);
      int64_t *p;
      if (use_realloc) {
        p = realloc(data, ncap * sizeof *p);
      } else {
        p = malloc(ncap * sizeof *p);
        if (p && len) memcpy(p, data, len * sizeof *p);
        free(data);
      }
      if (!p) { perror("alloc"); exit(1); }
      data = p;
      cap = ncap;
      grows++;
      copied += len;
    }
    data[len++] = (int64_t)i;
  }
  double t = now_s() - t0;
  printf("%-22s n=%8zu  %8.1f ms  grows=%6zu  copied(要素)=%12zu  copied/n=%8.1f  (last=%lld)\n", name, n,
         t * 1e3, grows, copied, (double)copied / (double)n, (long long)data[n - 1]);
  free(data);
}

int main(void) {
  size_t n = 2 * 1000 * 1000;
  run("x2  + malloc/memcpy", n, twice, 0);
  run("+4096 + malloc/memcpy", n, plus4k, 0);
  run("x2  + realloc", n, twice, 1);
  run("+4096 + realloc", n, plus4k, 1);
  return 0;
}
