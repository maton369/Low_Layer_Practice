// 予測 2-1: 符号付きオーバーフロー（未定義動作）が最適化で結果を変えることを観測する。
// 観測のために、run.sh は AGENTS.md の既定と違い Sanitizer なしでもビルドする（UB を検出させず実行させるため）。
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

// noinline: main に展開されると引数が定数として伝播し、-O0 との比較にならないため。
// コンパイラは「x + 1 はオーバーフローしない」と仮定してよいので、-O2 では常に 1 を返すコードになりうる。
__attribute__((noinline)) int plus_one_is_greater(int x) { return x + 1 > x; }

int main(int argc, char **argv) {
  // 値を実行時に与える: コンパイル時の定数にすると、最適化レベルに関係なく畳み込まれるため。
  int x = argc > 1 ? atoi(argv[1]) : INT_MAX;
  printf("x = %d, x + 1 > x -> %d\n", x, plus_one_is_greater(x));
  return 0;
}
