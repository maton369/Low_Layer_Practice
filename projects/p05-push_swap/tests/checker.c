// p05-push_swap の採点用の checker（課題の解答ではなく、採点の仕組み）。
// 使い方: checker <整数...> < 操作列
// 標準入力の操作を 1 行ずつ適用し、a が昇順で b が空なら "OK"、そうでなければ "KO"、
// 引数か操作が不正なら標準エラーに "Error" を書く。最後に操作の数を標準エラーに書く。
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  long *v;  // v[0] がスタックの一番上
  int n;
} stack;

static void push_top(stack *s, long x) {
  memmove(s->v + 1, s->v, sizeof *s->v * (size_t)s->n);
  s->v[0] = x;
  s->n++;
}
static long pop_top(stack *s) {
  long x = s->v[0];
  memmove(s->v, s->v + 1, sizeof *s->v * (size_t)(s->n - 1));
  s->n--;
  return x;
}
static void swap(stack *s) { if (s->n >= 2) { long t = s->v[0]; s->v[0] = s->v[1]; s->v[1] = t; } }
static void rot(stack *s) { if (s->n >= 2) { long t = pop_top(s); s->v[s->n++] = t; } }   // 一番上を一番下へ
static void rrot(stack *s) { if (s->n >= 2) { long t = s->v[--s->n]; push_top(s, t); } }  // 一番下を一番上へ

// 引数を 1 つの int に変換する。空・数字以外・範囲外は失敗。
static int parse_int(const char *str, long *out) {
  if (!*str) return -1;
  char *end;
  errno = 0;
  long x = strtol(str, &end, 10);
  if (*end || errno || x < INT_MIN || x > INT_MAX) return -1;
  *out = x;
  return 0;
}

static int apply(const char *op, stack *a, stack *b) {
  if (!strcmp(op, "sa")) swap(a);
  else if (!strcmp(op, "sb")) swap(b);
  else if (!strcmp(op, "ss")) swap(a), swap(b);
  else if (!strcmp(op, "pa")) { if (b->n) push_top(a, pop_top(b)); }
  else if (!strcmp(op, "pb")) { if (a->n) push_top(b, pop_top(a)); }
  else if (!strcmp(op, "ra")) rot(a);
  else if (!strcmp(op, "rb")) rot(b);
  else if (!strcmp(op, "rr")) rot(a), rot(b);
  else if (!strcmp(op, "rra")) rrot(a);
  else if (!strcmp(op, "rrb")) rrot(b);
  else if (!strcmp(op, "rrr")) rrot(a), rrot(b);
  else return -1;
  return 0;
}

int main(int argc, char **argv) {
  stack a = {calloc((size_t)argc, sizeof(long)), 0}, b = {calloc((size_t)argc, sizeof(long)), 0};
  if (!a.v || !b.v) return 2;
  for (int i = 1; i < argc; i++) {
    long x;
    if (parse_int(argv[i], &x) != 0) { fputs("Error\n", stderr); return 1; }
    for (int j = 0; j < a.n; j++)
      if (a.v[j] == x) { fputs("Error\n", stderr); return 1; }  // 重複
    a.v[a.n++] = x;
  }
  char line[16];
  long ops = 0;
  while (fgets(line, sizeof line, stdin)) {
    size_t len = strlen(line);
    if (len == 0 || line[len - 1] != '\n') { fputs("Error\n", stderr); return 1; }  // 改行で終わらない・長すぎる
    line[len - 1] = '\0';
    if (apply(line, &a, &b) != 0) { fputs("Error\n", stderr); return 1; }
    ops++;
  }
  int sorted = b.n == 0;
  for (int i = 1; i < a.n && sorted; i++) sorted = a.v[i - 1] < a.v[i];
  puts(sorted ? "OK" : "KO");
  fprintf(stderr, "ops=%ld\n", ops);
  free(a.v);
  free(b.v);
  return 0;
}
