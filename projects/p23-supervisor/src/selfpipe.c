// 読む順番 3/5
//   前に読む: src/options.c
//   次に読む: src/child.c
//   このファイルが使う: pipe・fcntl・sigaction・write・read（POSIX）
//   このファイルを使う: src/main.c
//
// self-pipe: シグナルを「pipe に書かれた 1 バイト」に変える仕組み。
//
//   カーネル ──SIGCHLD──> on_signal（割り込み。1 バイト書くだけ）──> pipe ──> main.c の poll が起きる ──> 読んで処理
//
// なぜ: メインのループは poll で「シグナル」と「時間切れ」を同時に待ちたい。ハンドラでフラグを立てるだけだと、
// 「フラグを見た → まだ 0 → poll で眠る」の間にシグナルが届いた場合、poll はそのシグナルで起きず、
// 次の出来事まで眠り続ける（SUBJECT.md の問い 2）。pipe に書いておけば、poll の前に届いた分も「読める」として残る。
//
// ハンドラが使うのは write だけ（async-signal-safe【仕様（signal-safety(7)）】）。printf・malloc は、
// 割り込まれた処理がそのロックを持っていると止まるので使わない（p08 の signal_basics.md）。
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include "supervisor.h"

// [0] = 読む側（main.c の poll が待つ）、[1] = 書く側（ハンドラが書く）。起動時に 1 回作り、終わるまで使う。
static int g_pipe[2] = {-1, -1};

static void on_signal(int signo) {
  // シグナルが届いたときに、カーネルがメインの処理を止めて呼ぶ。番号を 1 バイトにして pipe に書くだけ。
  //   例: 子が終わって SIGCHLD（17）が届いた
  //     pipe の中身   前 [ ]   後 [ 0x11 ]
  //
  // write が errno を変えると、割り込まれた側（例: poll の直後に errno を見ている所）が壊れるので、保存して戻す。
  int saved_errno = errno;
  unsigned char byte = (unsigned char)signo;
  // pipe が一杯（EAGAIN。非ブロックにしてあるので待たない）なら、この 1 バイトは捨てる。
  // SIGCHLD なら、すでに読まれていない SIGCHLD のバイトがあり、そのときに全部の子を回収するので困らない。
  if (write(g_pipe[1], &byte, 1) < 0) {
    // 何もしない（ハンドラの中では、報告する方法がない）
  }
  errno = saved_errno;
}

static int set_flags(int fd) {
  // fd を非ブロック（読む物・書く場所がなければ待たずに EAGAIN）、exec のときに閉じる、にする。
  //   非ブロック: ハンドラが pipe が一杯で止まると、メインの処理も永久に止まる。読む側も、空のときに止まらない
  //   FD_CLOEXEC: 子に pipe を渡さない（子が開ける fd の数が減らないように。テストの fdhog が数える）
  int flags = fcntl(fd, F_GETFL);
  if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return -1;
  return fcntl(fd, F_SETFD, FD_CLOEXEC);
}

int selfpipe_install(void) {
  // pipe を作り、SIGCHLD・SIGTERM・SIGINT のハンドラを on_signal にする。成功で 0、失敗で −1。
  //
  //   fd の表（例）    前          後
  //   3                （空き）    pipe の読む側（非ブロック、CLOEXEC）
  //   4                （空き）    pipe の書く側（非ブロック、CLOEXEC）
  if (pipe(g_pipe) != 0) return -1;
  if (set_flags(g_pipe[0]) != 0 || set_flags(g_pipe[1]) != 0) return -1;

  struct sigaction action;
  action.sa_handler = on_signal;
  sigemptyset(&action.sa_mask);
  // SA_RESTART: ハンドラの後、割り込まれた read・write などを自動でやり直す。poll はやり直されず EINTR で戻る
  // 【仕様（signal(7) の「Interruption of system calls」）】。main.c は poll の EINTR を「もう一度待つ」で扱う。
  // SA_NOCLDSTOP: 子が一時停止（SIGSTOP）しただけでは SIGCHLD を受けない（終わったときだけ知りたい）。
  action.sa_flags = SA_RESTART | SA_NOCLDSTOP;
  if (sigaction(SIGCHLD, &action, NULL) != 0) return -1;
  action.sa_flags = SA_RESTART;
  if (sigaction(SIGTERM, &action, NULL) != 0) return -1;
  if (sigaction(SIGINT, &action, NULL) != 0) return -1;
  return 0;
}

int selfpipe_read_fd(void) {
  // poll で待つための、読む側の fd。
  return g_pipe[0];
}

int selfpipe_next_signal(void) {
  // pipe から 1 バイト読み、シグナルの番号を返す。空なら 0。
  //   例: pipe [ 0x11 0x0f ] → 1 回目 17（SIGCHLD）、2 回目 15（SIGTERM）、3 回目 0（空）
  unsigned char byte;
  ssize_t got = read(g_pipe[0], &byte, 1);
  return got == 1 ? byte : 0;
}
