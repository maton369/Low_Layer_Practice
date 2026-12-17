// 00-4 Step 3: 作業領域の大きさを変えながら、メモリ読み込み 1 回の待ち時間を測る（pointer chasing）。
//
// 各ノードは次のノードの位置を持ち、ランダムな順序で 1 周する。次の読み込み先は前の読み込みの
// 結果で決まるので、CPU は読み込みを重ねられず、プリフェッチャも次の位置を予測できない。
// そのため 1 回あたりの時間 ≒ その大きさの領域が置かれた階層（L1・L2・…・DRAM）の待ち時間になる。
//
// ノードは 128 バイトごとに置く（同じキャッシュラインに 2 つのノードが入らないようにするため。
// このマシンのラインが 64 か 128 かは stride.c で確かめる）。
#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { NODE = 128 / sizeof(size_t) };  // ノードの間隔（size_t の個数）

static uint64_t rng = 0x9E3779B97F4A7C15u;
static uint64_t next_rand(void) {
  rng ^= rng << 13;
  rng ^= rng >> 7;
  rng ^= rng << 17;
  return rng;
}

static double now_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

int main(void) {
  for (size_t kib = 4; kib <= 256 * 1024; kib *= 2) {
    size_t bytes = kib * 1024, n = bytes / (NODE * sizeof(size_t));
    size_t *buf = malloc(bytes);
    size_t *order = malloc(n * sizeof *order);
    if (!buf || !order) return 1;
    // ランダムな巡回順序（Fisher–Yates）を作り、各ノードに次のノードの位置を書く。
    for (size_t i = 0; i < n; i++) order[i] = i;
    for (size_t i = n - 1; i > 0; i--) {
      size_t j = next_rand() % (i + 1), t = order[i];
      order[i] = order[j];
      order[j] = t;
    }
    for (size_t i = 0; i < n; i++) buf[order[i] * NODE] = order[(i + 1) % n] * NODE;
    free(order);

    size_t steps = 20 * 1000 * 1000, p = 0;
    for (size_t i = 0; i < n; i++) p = buf[p];  // 1 周してキャッシュを温める
    double t0 = now_ns();
    for (size_t i = 0; i < steps; i++) p = buf[p];
    double t1 = now_ns();
    // p を出力して、ループが最適化で消されないようにする。
    printf("%8zu KiB  %6.2f ns/load  (p=%zu)\n", kib, (t1 - t0) / (double)steps, p % 7);
    free(buf);
  }
  return 0;
}
