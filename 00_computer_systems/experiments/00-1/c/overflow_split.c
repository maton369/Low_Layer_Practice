// overflow.c と同じ判定を、加算と比較を別の文に分けて書いた版。
// GCC は -O0 でも `x + 1 > x` という式の形を構文木の段階で畳み込むことがある。
// 文を分けるとその畳み込みが効かず、-O0 では実際に加算命令が実行される（折り返しを観測できる）かを比べる。
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

__attribute__((noinline)) int plus_one_is_greater_split(int x) {
  int y = x + 1;
  return y > x;
}

int main(int argc, char **argv) {
  int x = argc > 1 ? atoi(argv[1]) : INT_MAX;
  printf("x = %d, (y = x + 1) > x -> %d\n", x, plus_one_is_greater_split(x));
  return 0;
}
