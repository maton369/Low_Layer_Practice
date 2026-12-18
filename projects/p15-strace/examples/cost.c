// 読む順番: 前 x7.c → このファイル → 次 run_observe.sh
// 使う: syscall（getppid を libc の都合を通さずに呼ぶ）
// 引数の回数（既定 100000）だけ getppid を呼ぶ。run_observe.sh が、追跡なし・ft_strace・strace で時間を比べる。
#define _GNU_SOURCE
#include <stdlib.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(int argc, char **argv) {
  long count = argc > 1 ? atol(argv[1]) : 100000;
  for (long i = 0; i < count; i++) syscall(SYS_getppid);
  return 0;
}
