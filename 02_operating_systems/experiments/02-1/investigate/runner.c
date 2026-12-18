// 02-1 Investigate: ジョブを実行して出力を集めるランナー。
// 「ジョブのコマンドは 0.1 秒で終わっているのに、ランナーが出力を返さずに止まる」と報告された。
//
// ランナーは起動時に、ログを転送するヘルパー（ここでは sleep 30 で代用）を常駐させる。
// その後、ジョブ（echo）を実行し、pipe から出力を EOF まで読む。
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t spawn(char *const argv[], int out_fd, int fd_to_close) {
  pid_t pid = fork();
  if (pid == 0) {
    if (out_fd >= 0) dup2(out_fd, 1);
    if (fd_to_close >= 0) close(fd_to_close);
    execvp(argv[0], argv);
    _exit(127);
  }
  return pid;
}

int main(int argc, char **argv) {
  int fixed = argc > 1 && strcmp(argv[1], "fixed") == 0;
  int fds[2];
  // 修正版: O_CLOEXEC を付けて作る。exec したプログラムには、この fd は引き継がれない。
  if ((fixed ? pipe2(fds, O_CLOEXEC) : pipe(fds)) < 0) return 1;

  // ヘルパーを常駐させる（ジョブの出力とは無関係）。
  char *helper[] = {"sleep", "30", NULL};
  pid_t h = spawn(helper, -1, -1);
  fprintf(stderr, "[runner %d] helper pid=%d\n", getpid(), h);

  // ジョブを実行する。出力を pipe の書き込み側へ。
  char *job[] = {"echo", "job output", NULL};
  pid_t j = spawn(job, fds[1], fds[0]);
  close(fds[1]);  // ランナー自身は書き込み側を閉じる（ここは正しい）

  char buf[256];
  ssize_t n, total = 0;
  while ((n = read(fds[0], buf, sizeof buf)) > 0) {  // EOF（0）まで読む
    fwrite(buf, 1, (size_t)n, stdout);
    total += n;
  }
  waitpid(j, NULL, 0);
  printf("[runner] job finished, read %zd bytes\n", total);
  kill(h, 15);
  waitpid(h, NULL, 0);
  return 0;
}
