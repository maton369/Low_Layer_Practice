// 不具合 6: 子の出力を EOF まで読むと、止まったまま終わらない。調べる道具: /proc、strace、gdb。
// 原因は pipe の書き込み側の閉じ忘れ（02-1 の Investigate と同じ種類）。-DFIXED で直した版になる。
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  // pipe を作る。fds[0] が読む側、fds[1] が書く側。
  int fds[2];
  if (pipe(fds) != 0) return 1;

  // 子を作る。子は書く側に "hello" を書いて終わる。
  pid_t pid = fork();
  if (pid == 0) {
    close(fds[0]);
    if (write(fds[1], "hello\n", 6) != 6) _exit(1);
    _exit(0);
  }

  // 親。読む側だけを使う。不具合のある版は、書く側（fds[1]）を閉じ忘れる。
  // 書く側を持つ人が 1 人でもいると、read は EOF（0）を返さず、データが来るのを待ち続ける。
  //   子が終わった後も、親自身が fds[1] を持っている → 誰も書かないのに EOF にならない
#ifdef FIXED
  close(fds[1]);
#endif

  // EOF まで読む。
  char buf[64];
  ssize_t got;
  while ((got = read(fds[0], buf, sizeof buf)) > 0) fwrite(buf, 1, (size_t)got, stdout);
  fflush(stdout);
  waitpid(pid, NULL, 0);
  printf("EOF まで読めた\n");
  return 0;
}
