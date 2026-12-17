// 01-2 Step 3: 同じ n 個の値の合計を、配列と連結リストで比べる。
// 連結リストは 2 通り: ノードを確保した順につなぐ（アドレスがほぼ連続）、ランダムな順につなぐ。
// ノードはどちらも 1 つずつ malloc する（実務の連結リストと同じ）。
#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

struct node {
  int64_t val;
  struct node *next;
};

static double now_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

static uint64_t rng = 0x9E3779B97F4A7C15u;
static uint64_t next_rand(void) {
  rng ^= rng << 13;
  rng ^= rng >> 7;
  rng ^= rng << 17;
  return rng;
}

static double list_sum(struct node *head, size_t n, int64_t *out) {
  double best = 1e30;
  for (int rep = 0; rep < 3; rep++) {
    int64_t s = 0;
    double t0 = now_ns();
    for (struct node *p = head; p; p = p->next) s += p->val;
    double t = (now_ns() - t0) / (double)n;
    if (t < best) best = t;
    *out = s;
  }
  return best;
}

int main(void) {
  for (size_t n = 1000; n <= 10 * 1000 * 1000; n *= 10) {
    int64_t *arr = malloc(n * sizeof *arr);
    struct node **nodes = malloc(n * sizeof *nodes);
    if (!arr || !nodes) return 1;
    for (size_t i = 0; i < n; i++) {
      arr[i] = (int64_t)i;
      nodes[i] = malloc(sizeof **nodes);
      if (!nodes[i]) return 1;
      nodes[i]->val = (int64_t)i;
    }
    // 確保した順につなぐ。
    for (size_t i = 0; i < n; i++) nodes[i]->next = i + 1 < n ? nodes[i + 1] : NULL;
    int64_t s1, s2, s3 = 0;
    double t_seq = list_sum(nodes[0], n, &s1);
    // ランダムな順につなぎ直す（同じノード、同じ値の集合）。
    for (size_t i = n - 1; i > 0; i--) {
      size_t j = next_rand() % (i + 1);
      struct node *t = nodes[i];
      nodes[i] = nodes[j];
      nodes[j] = t;
    }
    for (size_t i = 0; i < n; i++) nodes[i]->next = i + 1 < n ? nodes[i + 1] : NULL;
    double t_rand = list_sum(nodes[0], n, &s2);
    double best = 1e30;
    for (int rep = 0; rep < 3; rep++) {
      int64_t s = 0;
      double t0 = now_ns();
      for (size_t i = 0; i < n; i++) s += arr[i];
      double t = (now_ns() - t0) / (double)n;
      if (t < best) best = t;
      s3 = s;
    }
    printf("n=%9zu  array=%6.2f  list(確保順)=%6.2f  list(ランダム順)=%7.2f ns/要素  (sum equal=%d)\n", n, best,
           t_seq, t_rand, s1 == s2 && s2 == s3);
    for (size_t i = 0; i < n; i++) free(nodes[i]);
    free(nodes);
    free(arr);
  }
  return 0;
}
