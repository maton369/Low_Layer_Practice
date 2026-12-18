// テスト用の子: fork し、子が "child\n" を書いて 0 で終わる。親は子を待ってから "parent\n" を書く。
#define _POSIX_C_SOURCE 200809L
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  pid_t pid = fork();
  if (pid == 0) {
    if (write(1, "child\n", 6) != 6) _exit(1);
    _exit(0);
  }
  waitpid(pid, NULL, 0);
  if (write(1, "parent\n", 7) != 7) return 1;
  return 0;
}
