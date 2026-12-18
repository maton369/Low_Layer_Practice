// テスト用の子: /dev/null を開けるだけ開き、開けた数を標準出力に書く。RLIMIT_NOFILE の確認用。
#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <stdio.h>

int main(void) {
  int opened = 0;
  while (open("/dev/null", O_RDONLY) >= 0) opened++;
  printf("opened=%d\n", opened);
  return 0;
}
