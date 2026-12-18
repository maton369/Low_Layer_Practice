// 02-1 Step 3: シェルの "ls / | wc -l" を、fork・exec・pipe・dup2・wait で自分で組み立てる。
// strace -f で、シェルが内部で呼んでいるシステムコールと同じ流れになっていることを確かめる。
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  int fds[2];  // fds[0] が読み込み側、fds[1] が書き込み側
  if (pipe(fds) < 0) { perror("pipe"); return 1; }

  pid_t ls = fork();
  if (ls == 0) {
    // 子 1: 標準出力（fd 1）を pipe の書き込み側に付け替えてから ls を実行する。
    dup2(fds[1], 1);
    close(fds[0]);
    close(fds[1]);  // 付け替えた後は元の fd は要らない
    execlp("ls", "ls", "/", (char *)NULL);
    perror("exec ls");  // exec が戻ってくるのは失敗したときだけ
    _exit(127);
  }
  pid_t wc = fork();
  if (wc == 0) {
    // 子 2: 標準入力（fd 0）を pipe の読み込み側に付け替えてから wc を実行する。
    dup2(fds[0], 0);
    close(fds[0]);
    close(fds[1]);  // ★ これを閉じないと、wc は自分が持つ書き込み側のせいで EOF を受け取れない
    execlp("wc", "wc", "-l", (char *)NULL);
    perror("exec wc");
    _exit(127);
  }
  // 親: pipe の両端を閉じる（★ 閉じないと wc が終わらない）。
  close(fds[0]);
  close(fds[1]);
  int st;
  waitpid(ls, &st, 0);
  printf("ls exit=%d\n", WEXITSTATUS(st));
  waitpid(wc, &st, 0);
  printf("wc exit=%d\n", WEXITSTATUS(st));
  return 0;
}
