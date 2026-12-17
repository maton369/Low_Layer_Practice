// alloc.h のテスト。ASan・UBSan 付きで実行する（run.sh）。
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "alloc.h"

static void test_pool_basic(void) {
  struct pool p;
  assert(pool_init(&p, 0, 8) == -1);
  assert(pool_init(&p, 24, 0) == -1);
  assert(pool_init(&p, 24, 8) == 0);
  void *a = pool_alloc(&p), *b = pool_alloc(&p);
  assert(a && b && a != b);
  assert((uintptr_t)a % 16 == 0 && (uintptr_t)b % 16 == 0);
  memset(a, 0xAA, 24);
  memset(b, 0xBB, 24);
  assert(((unsigned char *)a)[23] == 0xAA);  // 隣の枠に書き込みがはみ出していない
  assert(p.live == 2);
  pool_free(&p, a);
  assert(p.live == 1);
  void *c = pool_alloc(&p);
  assert(c == a);  // 直前に解放した枠を再利用する（LIFO: キャッシュに残っている可能性が高い）
  pool_free(&p, b);
  pool_free(&p, c);
  assert(p.live == 0);
  pool_destroy(&p);
}

static void test_pool_many_chunks(void) {
  struct pool p;
  assert(pool_init(&p, 40, 100) == 0);
  enum { N = 10000 };
  static void *ptrs[N];
  for (int i = 0; i < N; i++) {
    ptrs[i] = pool_alloc(&p);
    assert(ptrs[i]);
    memset(ptrs[i], i & 0xff, 40);
  }
  for (int i = 0; i < N; i++) assert(((unsigned char *)ptrs[i])[39] == (i & 0xff));
  for (int i = 0; i < N; i += 2) pool_free(&p, ptrs[i]);
  assert(p.live == N / 2);
  for (int i = 0; i < N; i += 2) ptrs[i] = pool_alloc(&p);
  assert(p.live == N);
  pool_destroy(&p);
}

static void test_pool_rejects_overflow(void) {
  struct pool p;
  assert(pool_init(&p, SIZE_MAX - 4, 2) == -1);  // 切り上げであふれる
  assert(pool_init(&p, 1 << 20, SIZE_MAX / 1024) == -1);  // 枠の大きさ × 枠の数があふれる
}

static void test_arena(void) {
  struct arena a;
  arena_init(&a, 4096);
  size_t aligns[] = {1, 2, 8, 16, 64};
  for (int round = 0; round < 3; round++) {
    for (int i = 0; i < 1000; i++) {
      size_t al = aligns[i % 5];
      char *x = arena_alloc(&a, (size_t)(i % 37) + 1, al);
      assert(x && (uintptr_t)x % al == 0);
      memset(x, 0x5A, (size_t)(i % 37) + 1);
    }
    char *big = arena_alloc(&a, 100000, 16);  // ブロックより大きい確保
    assert(big && (uintptr_t)big % 16 == 0);
    memset(big, 1, 100000);
    arena_reset(&a);
  }
  assert(arena_alloc(&a, 8, 3) == NULL);             // align が 2 のべき乗でない
  assert(arena_alloc(&a, SIZE_MAX - 8, 16) == NULL); // あふれる
  arena_destroy(&a);
}

int main(void) {
  test_pool_basic();
  test_pool_many_chunks();
  test_pool_rejects_overflow();
  test_arena();
  puts("ok");
  return 0;
}
