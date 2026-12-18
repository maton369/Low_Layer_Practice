// 読む順番 7/7（全体の順番と依存は docs/push_swap_basics.md の「読む順番」）
//   前に読む: src/sort.c
//   次に読む: なし（p05 はここで終わり。次の課題は p06-malloc）
//   このファイルが使う: src/parse.c、src/stack.c、src/ops.c、src/sort_small.c、src/sort.c、p01-libft の ft_putstr_fd
//   このファイルを使う: なし（プログラムの入口）
//
// push_swap <整数...>。引数を検査して順位にし、a に積んで並べ替え、操作の列を出力する。
#include <stdlib.h>

#include "libft.h"
#include "push_swap.h"

static int is_sorted(const t_stack *a) {
  // 上から昇順になっていれば 1。
  for (size_t i = 1; i < a->size; i++)
    if (stack_at(a, i - 1) > stack_at(a, i)) return 0;
  return 1;
}

int main(int argc, char **argv) {
  // 以下の行ごとの例: push_swap 40 -7 15

  // 引数がなければ何もしない。
  if (argc < 2) return 0;

  // 検査して順位にする。ranks = {2, 0, 1}。不正なら標準エラーに "Error" を書いて 1 で終わる（仕様）。
  int *ranks = NULL;
  int parsed = parse_ranks(argc, argv, &ranks);
  if (parsed != 0) {
    ft_putstr_fd("Error\n", 2);
    return 1;
  }

  // 2 つのスタック。どちらも全要素が入る大きさにする。
  size_t n = (size_t)(argc - 1);
  static t_ps ps;  // out（4 KiB）を含むので static に置く
  if (stack_init(&ps.a, n) != 0 || stack_init(&ps.b, n) != 0) {
    ft_putstr_fd("Error\n", 2);
    free(ranks);
    stack_free(&ps.a);
    stack_free(&ps.b);
    return 1;
  }

  // 最初の引数が一番上になるよう、前から順に一番下へ入れる。
  //   ranks 2 0 1 → a は上から 2 0 1
  for (size_t i = 0; i < n; i++) stack_push_bottom(&ps.a, ranks[i]);
  free(ranks);

  // すでに並んでいなければ並べる。3 個以下は表で、4 個以上は sort.c で。
  //   2 0 1 → ra → 0 1 2（"ra" の 1 行）
  if (!is_sorted(&ps.a)) {
    if (n <= 3)
      sort_small(&ps);
    else
      sort_large(&ps);
  }

  // ためた操作を書き出して終わる。
  flush_ops(&ps);
  stack_free(&ps.a);
  stack_free(&ps.b);
  return 0;
}
