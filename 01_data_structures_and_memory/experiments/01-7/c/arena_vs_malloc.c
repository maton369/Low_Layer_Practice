// 01-7 Step 3: 小さなノードを大量に確保して捨てる処理（例: リクエストごとの解析木）を、
// malloc/free と、まとめて捨てるアリーナ（bump allocator）で比べる。
#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct node {
  struct node *left, *right;
  int64_t val;
};  // 24 バイト

static double now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

// 深さ d の完全二分木を作る。alloc は確保関数。
static struct node *build(int d, struct node *(*alloc)(void)) {
  struct node *n = alloc();
  n->val = d;
  n->left = d > 0 ? build(d - 1, alloc) : NULL;
  n->right = d > 0 ? build(d - 1, alloc) : NULL;
  return n;
}

static void free_tree(struct node *n) {
  if (!n) return;
  free_tree(n->left);
  free_tree(n->right);
  free(n);
}

static int64_t sum(const struct node *n) { return n ? n->val + sum(n->left) + sum(n->right) : 0; }

static struct node *heap_alloc(void) { return malloc(sizeof(struct node)); }

// アリーナ: 大きな領域の先頭から順に切り出すだけ（解放は全体を一度に）。
static char *arena_buf;
static size_t arena_off, arena_cap;
static struct node *arena_alloc(void) {
  size_t a = _Alignof(struct node);
  arena_off = (arena_off + a - 1) & ~(a - 1);
  if (arena_off + sizeof(struct node) > arena_cap) abort();
  struct node *n = (struct node *)(arena_buf + arena_off);
  arena_off += sizeof(struct node);
  return n;
}

int main(void) {
  const int depth = 20;  // 2^21 − 1 ≈ 210 万ノード
  const int rounds = 5;
  arena_cap = ((size_t)1 << (depth + 1)) * sizeof(struct node) + 64;
  arena_buf = malloc(arena_cap);
  if (!arena_buf) return 1;
  memset(arena_buf, 0, arena_cap);  // ページを先に割り当てておく（初回のページフォルトを計測から外す）
  double best_m = 1e30, best_a = 1e30;
  int64_t s1 = 0, s2 = 0;
  for (int r = 0; r < rounds; r++) {
    double t0 = now_ms();
    struct node *t = build(depth, heap_alloc);
    s1 = sum(t);
    free_tree(t);
    double t1 = now_ms();
    arena_off = 0;
    struct node *u = build(depth, arena_alloc);
    s2 = sum(u);
    arena_off = 0;  // 全体を一度に捨てる（O(1)）
    double t2 = now_ms();
    if (t1 - t0 < best_m) best_m = t1 - t0;
    if (t2 - t1 < best_a) best_a = t2 - t1;
  }
  printf("ノード %d 個の木を作って捨てる（%d 回の最小）: malloc/free %.1f ms  アリーナ %.1f ms  (sum equal=%d)\n",
         (1 << (depth + 1)) - 1, rounds, best_m, best_a, s1 == s2);
  free(arena_buf);
  return 0;
}
