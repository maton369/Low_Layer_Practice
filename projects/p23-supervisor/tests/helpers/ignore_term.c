// テスト用の子: SIGTERM を無視して、引数の秒数（既定 30）眠る。監視役が期限の後に SIGKILL を送るかを確かめる。
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
  signal(SIGTERM, SIG_IGN);
  unsigned seconds = argc > 1 ? (unsigned)atoi(argv[1]) : 30;
  while (seconds > 0) seconds = sleep(seconds);
  return 0;
}
