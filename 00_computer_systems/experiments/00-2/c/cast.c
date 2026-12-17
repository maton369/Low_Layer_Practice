// 00-2 §7: C で範囲外の double を int64_t に変換する（未定義動作）。
// UBSan のどのオプションで検出されるかを見る（run.sh 参照）。
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

__attribute__((noinline)) int64_t to_i64(double d) { return (int64_t)d; }

int main(int argc, char **argv) {
  double d = argc > 1 ? atof(argv[1]) : 1e300;
  printf("(int64_t)%g = %lld\n", d, (long long)to_i64(d));
  return 0;
}
