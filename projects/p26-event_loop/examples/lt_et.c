// 読む順番: 前 docs/loop_basics.md の 3 節 → このファイル → 次 run_observe.sh
// 使う: epoll・pipe（Linux）
// pipe に 10 バイト書いておき、epoll_wait で起こされるたびに 1 バイトだけ読む。レベルトリガとエッジトリガで、
// 何回起こされるかを比べる（10 回まで。起こされなければ 100 ms で諦める）。
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <sys/epoll.h>
#include <unistd.h>

static void run(const char *label, unsigned extra) {
  int fds[2];
  if (pipe2(fds, O_NONBLOCK) != 0 || write(fds[1], "0123456789", 10) != 10) return;
  int ep = epoll_create1(0);
  struct epoll_event ev = {.events = EPOLLIN | extra, .data.fd = fds[0]};
  epoll_ctl(ep, EPOLL_CTL_ADD, fds[0], &ev);
  int wakeups = 0, bytes = 0;
  for (int i = 0; i < 10; i++) {
    struct epoll_event got;
    if (epoll_wait(ep, &got, 1, 100) != 1) break;  // 100 ms 起こされなかった
    wakeups++;
    char c;
    if (read(fds[0], &c, 1) == 1) bytes++;
  }
  printf("%-20s 起こされた回数 %2d、読んだバイト %2d（残り %2d バイトは pipe の中）\n", label, wakeups, bytes, 10 - bytes);
  close(ep);
  close(fds[0]);
  close(fds[1]);
}

int main(void) {
  run("レベルトリガ", 0);
  run("エッジトリガ（EPOLLET）", EPOLLET);
  return 0;
}
