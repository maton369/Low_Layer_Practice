// ft_printf と標準の printf で、write(2) が何回呼ばれるかを strace で比べる（docs/varargs_basics.md の「観測の実演」）。
// 実行: docker compose run --rm lab bash projects/p02-ft_printf/examples/run_observe.sh
#include <stdio.h>

#include "ft_printf.h"

int main(void) {
  ft_printf("ft_printf 1: %d\n", 1);
  ft_printf("ft_printf 2: %s\n", "two");
  ft_printf("ft_printf 3: %x\n", 255);
  printf("printf 1: %d\n", 1);
  printf("printf 2: %s\n", "two");
  printf("printf 3: %x\n", 255);
  return 0;  // printf のバッファは、exit のときにまとめて書き出される
}
