// get_next_line が read をどう呼ぶかを strace で見る。引数が "stop" なら 1 行だけ読んでやめる（持ち越しが残る）。
// 実行: docker compose run --rm lab bash projects/p03-get_next_line/examples/run_observe.sh
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "get_next_line.h"

int main(int argc, char **argv) {
  int fd = open(argv[1], O_RDONLY);
  int stop_early = argc > 2 && strcmp(argv[2], "stop") == 0;
  char *line;
  while ((line = get_next_line(fd)) != NULL) {
    printf("行: [%s]\n", line);
    fflush(stdout);
    free(line);
    if (stop_early) break;  // 2 行目以降を読まずにやめる
  }
  close(fd);
  return 0;
}
