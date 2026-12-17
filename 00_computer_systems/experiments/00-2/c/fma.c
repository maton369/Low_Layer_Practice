// 00-2 §6: C コンパイラが x*y + z を FMA にまとめるか（浮動小数点の縮約、-ffp-contract）を確かめる。
// run.sh は -std=c17（ISO 準拠）と -std=gnu17（GNU 拡張、GCC の既定）の両方でコンパイルしてアセンブリを比べる。
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

__attribute__((noinline)) double mul_add(double x, double y, double z) { return x * y + z; }

int main(int argc, char **argv) {
  (void)argv;
  // argc を使って値を実行時に決め、コンパイル時の定数畳み込みを防ぐ。
  double x = 1.0 + ldexp(1.0, -30) * argc;
  printf("x*x - 1 = %.17g (2^-29 = %.17g)\n", mul_add(x, x, -1.0), ldexp(1.0, -29));
  return 0;
}
