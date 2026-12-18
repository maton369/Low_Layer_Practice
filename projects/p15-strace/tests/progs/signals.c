// テスト用の子: SIGUSR1 を自分に送って受け取り、最後に SIGTERM で終わる。
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <unistd.h>

static void on_usr1(int signo) {
  (void)signo;
  if (write(1, "got\n", 4) < 0) _exit(1);
}

int main(void) {
  signal(SIGUSR1, on_usr1);
  raise(SIGUSR1);
  raise(SIGTERM);
  return 0;
}
