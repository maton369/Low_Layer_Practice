// 00-4 Step 3: 読み込みの間隔（stride）を変えて、1 回の読み込みの平均時間を測る。
//
// 256 MiB（キャッシュより十分大きい）を、stride バイトおきに 1 バイトずつ読む。
// stride がキャッシュラインより小さいと、1 回 DRAM から運んだラインを何回か使える。
// stride がラインの大きさ以上になると、毎回別のラインを運ぶので、1 回あたりの時間が増えなくなる。
// その曲がり角が実効的なラインの大きさの手がかりになる（プリフェッチャが隣のラインも運ぶと、
// 曲がり角はラインより大きい位置に見えることがある）。
#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

int main(void) {
  size_t bytes = (size_t)256 << 20;
  volatile uint8_t *buf = malloc(bytes);
  if (!buf) return 1;
  memset((void *)buf, 1, bytes);  // ページを実際に割り当てる（初回アクセスのページフォルトを計測から外す）
  for (size_t stride = 1; stride <= 1024; stride *= 2) {
    double best = 1e30;
    unsigned sum = 0;
    for (int rep = 0; rep < 3; rep++) {  // 3 回のうち最小値（他のプロセスの影響を減らす）
      double t0 = now_ns();
      for (size_t i = 0; i < bytes; i += stride) sum += buf[i];
      double t = (now_ns() - t0) / (double)(bytes / stride);
      if (t < best) best = t;
    }
    printf("stride %5zu B  %6.2f ns/load  (sum=%u)\n", stride, best, sum % 7);
  }
  return 0;
}
