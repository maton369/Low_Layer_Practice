// asmfuncs.S のテスト。C の参照実装と比べる。
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "asmfuncs.h"

static uint64_t ref_sum(const uint64_t *p, size_t n) {
  uint64_t s = 0;
  for (size_t i = 0; i < n; i++) s += p[i];
  return s;
}

static uint64_t sq(uint64_t x) { return x * x; }

static size_t calls;
static uint64_t last_arg;
static int in_order = 1;
// 呼ばれた回数と順序を記録する。
static uint64_t record(uint64_t x) {
  if (calls > 0 && x != last_arg + 1) in_order = 0;
  last_arg = x;
  calls++;
  return x;
}

// 可変長引数と double の書式を使う: printf 系は sp の 16 バイト境界を前提にする。
// map_sum がフレームを壊していれば、ここで異常終了するか値が変わる。
static uint64_t format_double(uint64_t x) {
  char buf[64];
  int len = snprintf(buf, sizeof buf, "%.3f|%" PRIu64, (double)x / 7.0, x);
  return (uint64_t)len;
}

static uint64_t xorshift(uint64_t *s) {
  *s ^= *s << 13;
  *s ^= *s >> 7;
  *s ^= *s << 17;
  return *s;
}

int main(void) {
  // 空配列: p を読まない（NULL を渡しても安全）。
  assert(sum_u64(NULL, 0) == 0);
  assert(map_sum(NULL, 0, sq) == 0);

  uint64_t one[] = {42};
  assert(sum_u64(one, 1) == 42);
  assert(map_sum(one, 1, sq) == 42 * 42);

  // 2^64 を法とする折り返し。
  uint64_t wrap[] = {UINT64_MAX, 2};
  assert(sum_u64(wrap, 2) == 1);

  // 呼び出しの回数・順序。
  uint64_t seq[] = {10, 11, 12, 13, 14};
  assert(map_sum(seq, 5, record) == 60);
  assert(calls == 5 && in_order);

  // sp の境界を前提とする関数を呼ぶ。
  uint64_t fmt[] = {1, 700, 123456};
  uint64_t want = 0;
  for (size_t i = 0; i < 3; i++) want += format_double(fmt[i]);
  assert(map_sum(fmt, 3, format_double) == want);

  // 乱数の配列で参照実装と比べる。呼び出しをまたいで生きる変数（s, total）が、
  // map_sum の後でも壊れていないことも確かめる（-O2 では callee-saved レジスタに置かれる）。
  uint64_t s = 0x9E3779B97F4A7C15u, total = 0;
  for (int round = 0; round < 1000; round++) {
    uint64_t a[37];
    size_t n = (size_t)(xorshift(&s) % 38);
    for (size_t i = 0; i < n; i++) a[i] = xorshift(&s);
    uint64_t before = s;
    assert(sum_u64(a, n) == ref_sum(a, n));
    uint64_t want_sq = 0;
    for (size_t i = 0; i < n; i++) want_sq += sq(a[i]);
    assert(map_sum(a, n, sq) == want_sq);
    assert(s == before);
    total += n;
  }
  printf("ok (%" PRIu64 " elements)\n", total);
  return 0;
}
