// 読む順番 1/7（全体の順番と依存は docs/push_swap_basics.md の「読む順番」）
//   前に読む: docs/push_swap_basics.md
//   次に読む: src/stack.c
//   このファイルが使う: なし
//   このファイルを使う: src/ の全ファイル
//
// p05-push_swap の型と関数の宣言。
#ifndef PUSH_SWAP_H
#define PUSH_SWAP_H

#include <stddef.h>

// ---- スタック（stack.c）: リングバッファで表す（01-2） ----
//
// 箱の列 data を輪のように使い、head が一番上の要素の位置。要素 i（上から i 番目）は data[(head + i) % cap]。
// 一番上を一番下へ回す（ra）は、上を取り出して下に入れるだけで、ほかの要素を動かさない（O(1)）。
//
//   例: cap 5、上から 3 1 2（head = 3）
//
//   data   [0]   [1]   [2]   [3]   [4]
//          1     2     ?     3     ?        ← 輪なので [4] の次は [0]
//                            ^ head（一番上 = 3）。上から 3 → 1 → 2
//
//   cap:  箱の数（要素の最大数。a と b の両方とも、全要素の数にしておく）
//   head: 一番上の要素の位置
//   size: 今の要素の数
typedef struct s_stack {
  int *data;
  size_t cap;
  size_t head;
  size_t size;
} t_stack;

int stack_init(t_stack *s, size_t cap);
void stack_free(t_stack *s);
int stack_at(const t_stack *s, size_t i);
void stack_push_top(t_stack *s, int value);
int stack_pop_top(t_stack *s);
void stack_push_bottom(t_stack *s, int value);
int stack_pop_bottom(t_stack *s);

// ---- 2 つのスタックと 11 の操作（ops.c） ----
typedef enum e_op { SA, SB, SS, PA, PB, RA, RB, RR, RRA, RRB, RRR } t_op;

// 操作を適用し、その名前を出力にためる。count は出した操作の数。
typedef struct s_ps {
  t_stack a;
  t_stack b;
  char out[4096];
  size_t out_len;
  long count;
} t_ps;

void do_op(t_ps *ps, t_op op);
void do_op_times(t_ps *ps, t_op op, size_t times);
void flush_ops(t_ps *ps);

// ---- 引数（parse.c） ----
int parse_ranks(int argc, char **argv, int **ranks);

// ---- 並べ替え（sort_small.c・sort.c） ----
void sort_small(t_ps *ps);
void sort_large(t_ps *ps);

#endif
