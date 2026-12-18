// 読む順番 3/7（全体の順番と依存は docs/push_swap_basics.md の「読む順番」）
//   前に読む: src/stack.c
//   次に読む: src/parse.c
//   このファイルが使う: src/stack.c、p01-libft の ft_memcpy・ft_strlen
//   このファイルを使う: src/sort_small.c・src/sort.c（do_op・do_op_times）、src/main.c（flush_ops）
//
// 11 の操作を 2 つのスタックに適用し、操作の名前を 1 行ずつ出力にためる。
// 操作は数千回になるので、1 回ごとに write せず、4096 バイトたまったら書く（p02 の out.c と同じ考え方）。
#include <unistd.h>

#include "libft.h"
#include "push_swap.h"

// 操作の名前の表。t_op の値（SA = 0 …）を添字に使う。
static const char *const NAMES[] = {"sa", "sb", "ss", "pa", "pb", "ra", "rb", "rr", "rra", "rrb", "rrr"};

void flush_ops(t_ps *ps) {
  // ためた操作の名前を標準出力に書く（全部書けるまで繰り返す）。
  const char *pos = ps->out;
  size_t left = ps->out_len;
  while (left > 0) {
    ssize_t written = write(1, pos, left);
    if (written <= 0) break;
    pos += written;
    left -= (size_t)written;
  }
  ps->out_len = 0;
}

static void record(t_ps *ps, t_op op) {
  // 名前と改行を out に足す。入りきらなければ先に書き出す。
  //   例: RA → "ra\n" の 3 バイト
  size_t len = ft_strlen(NAMES[op]);
  if (ps->out_len + len + 1 > sizeof ps->out) flush_ops(ps);
  ft_memcpy(ps->out + ps->out_len, NAMES[op], len);
  ps->out[ps->out_len + len] = '\n';
  ps->out_len += len + 1;
  ps->count++;
}

static void swap_top(t_stack *s) {
  // 上の 2 つを入れ替える。2 つ未満なら何もしない（仕様どおり）。
  //   例: 上から 3 1 2 → 1 3 2
  if (s->size < 2) return;
  int first = stack_pop_top(s);
  int second = stack_pop_top(s);
  stack_push_top(s, first);
  stack_push_top(s, second);
}

static void rotate(t_stack *s) {
  // 一番上を一番下へ。上から 3 1 2 → 1 2 3。1 つ以下なら変わらない。
  if (s->size < 2) return;
  stack_push_bottom(s, stack_pop_top(s));
}

static void reverse_rotate(t_stack *s) {
  // 一番下を一番上へ。上から 3 1 2 → 2 3 1。
  if (s->size < 2) return;
  stack_push_top(s, stack_pop_bottom(s));
}

void do_op(t_ps *ps, t_op op) {
  // 操作 op を a・b に適用し、名前を記録する。
  //   例: PB は a の一番上を b の一番上へ。a 上から 3 1 2、b 空 → a 1 2、b 3
  if (op == SA || op == SS) swap_top(&ps->a);
  if (op == SB || op == SS) swap_top(&ps->b);
  if (op == PA && ps->b.size > 0) stack_push_top(&ps->a, stack_pop_top(&ps->b));
  if (op == PB && ps->a.size > 0) stack_push_top(&ps->b, stack_pop_top(&ps->a));
  if (op == RA || op == RR) rotate(&ps->a);
  if (op == RB || op == RR) rotate(&ps->b);
  if (op == RRA || op == RRR) reverse_rotate(&ps->a);
  if (op == RRB || op == RRR) reverse_rotate(&ps->b);
  record(ps, op);
}

void do_op_times(t_ps *ps, t_op op, size_t times) {
  // 同じ操作を times 回。ra を 3 回なら "ra" を 3 行。
  while (times-- > 0) do_op(ps, op);
}
