// この環境で実際に動く strlen（glibc）の正体を gdb で見る。
// 実行: docker compose run --rm lab bash -c 'cd projects/p01-libft && make -s observe && gdb -q -batch -x examples/which_strlen.gdb build/which_strlen'
#include <string.h>

int main(int argc, char **argv) {
  (void)argc;
  return (int)strlen(argv[0]) > 0 ? 0 : 1;
}
