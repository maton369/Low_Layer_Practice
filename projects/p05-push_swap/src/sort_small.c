// 読む順番 5/7（全体の順番と依存は docs/push_swap_basics.md の「読む順番」）
//   前に読む: src/parse.c
//   次に読む: src/sort.c
//   このファイルが使う: src/ops.c（do_op）、src/stack.c（stack_at）
//   このファイルを使う: src/sort.c（a に 3 個以下が残ったとき）、src/main.c（全体が 3 個以下のとき）
//
// a の 2 個か 3 個を、最少の操作で昇順（一番上が最小）にする。b は使わない。
// 3 個の並び方は 6 通りしかないので、全部を表にして、それぞれの最少の操作を決めてある（幅優先探索で確かめた最少。docs の 3 節）。
#include "push_swap.h"

void sort_small(t_ps *ps) {
  // 以下の行ごとの例: a が上から 2 1 0（順位）

  // 2 個なら、逆のときだけ sa。
  if (ps->a.size == 2) {
    if (stack_at(&ps->a, 0) > stack_at(&ps->a, 1)) do_op(ps, SA);
    return;
  }
  if (ps->a.size != 3) return;

  // 上から first・second・third。大小の関係だけを見るので、順位でも値でも同じ。
  //   first 2、second 1、third 0
  int first = stack_at(&ps->a, 0);
  int second = stack_at(&ps->a, 1);
  int third = stack_at(&ps->a, 2);

  // 6 通りの並び方（小 = 0、中 = 1、大 = 2 で書く）ごとの操作。
  //   0 1 2   何もしない
  //   0 2 1   rra → 1 0 2 → sa → 0 1 2              （2 回）
  //   1 0 2   sa → 0 1 2                             （1 回）
  //   1 2 0   rra → 0 1 2                            （1 回）
  //   2 0 1   ra → 0 1 2                             （1 回）
  //   2 1 0   sa → 1 2 0 → rra → 0 1 2              （2 回）← この例
  if (first < second && second > third && first < third) {
    do_op(ps, RRA);
    do_op(ps, SA);
  } else if (first > second && second < third && first < third) {
    do_op(ps, SA);
  } else if (first < second && second > third && first > third) {
    do_op(ps, RRA);
  } else if (first > second && second < third && first > third) {
    do_op(ps, RA);
  } else if (first > second && second > third) {
    do_op(ps, SA);
    do_op(ps, RRA);
  }
}
