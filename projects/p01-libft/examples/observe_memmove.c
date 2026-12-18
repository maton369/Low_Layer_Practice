// gdb で ft_memmove を 1 回ずつ止めて、箱の中身を見る（docs/memory_basics.md の「観測の実演」）。
// 実行: docker compose run --rm lab bash -c 'cd projects/p01-libft && make -s observe && gdb -q -batch -x examples/memmove.gdb build/observe_memmove'
#include "libft.h"

int main(void) {
  char buf[8] = "abcdo";  // 080: a b c d o 00 00 00
  ft_memmove(buf + 2, buf, 4);
  return buf[2] == 'a' ? 0 : 1;
}
