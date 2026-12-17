// vec.c のテスト。ASan・UBSan 付きで実行する（run.sh）。
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "vec.h"

static void test_empty_and_free_twice(void) {
  struct vec v = VEC_INIT;
  assert(v.len == 0 && v.cap == 0 && v.data == NULL);
  vec_free(&v);
  vec_free(&v);
}

static void test_push_get_and_growth(void) {
  struct vec v = VEC_INIT;
  size_t grows = 0, prev = 0;
  for (int64_t i = 0; i < 100000; i++) {
    assert(vec_push(&v, i * 3) == 0);
    if (v.cap != prev) {
      grows++;
      assert(prev == 0 ? v.cap == 4 : v.cap == prev * 2);  // 最小 4、以後 2 倍
      prev = v.cap;
    }
    assert(v.len <= v.cap);
  }
  assert(v.len == 100000);
  for (size_t i = 0; i < v.len; i++) assert(vec_get(&v, i) == (int64_t)i * 3);
  assert(grows == 16);  // 4 → 8 → … → 131072
  vec_free(&v);
  assert(v.data == NULL && v.len == 0 && v.cap == 0);
}

static void test_reserve_avoids_reallocation(void) {
  struct vec v = VEC_INIT;
  assert(vec_reserve(&v, 1000) == 0);
  assert(v.cap >= 1000);
  int64_t *before = v.data;
  for (int i = 0; i < 1000; i++) assert(vec_push(&v, i) == 0);
  assert(v.data == before);  // 予約した範囲では移動しない
  vec_free(&v);
}

static void test_overflow_is_rejected_and_vec_is_unchanged(void) {
  struct vec v = VEC_INIT;
  assert(vec_push(&v, 7) == 0);
  struct vec saved = v;
  assert(vec_reserve(&v, SIZE_MAX) == -1);            // len + additional があふれる
  assert(vec_reserve(&v, SIZE_MAX / 8) == -1);        // 要素数 × 8 バイトがあふれる
  assert(vec_reserve(&v, SIZE_MAX / 16) == -1);       // 計算はあふれないが確保できない（PTRDIFF_MAX 超）
  assert(v.data == saved.data && v.len == saved.len && v.cap == saved.cap);
  assert(vec_get(&v, 0) == 7);
  vec_free(&v);
}

int main(void) {
  test_empty_and_free_twice();
  test_push_get_and_growth();
  test_reserve_avoids_reallocation();
  test_overflow_is_rejected_and_vec_is_unchanged();
  puts("ok");
  return 0;
}
