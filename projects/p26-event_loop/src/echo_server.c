// 読む順番 3/3
//   前に読む: src/event_loop.c
//   次に読む: なし（tests/run_tests.sh・tests/clients.py で動きを確かめる）
//   このファイルが使う: include/event_loop.h、socket・accept4・recv・send・signalfd（Linux）
//   このファイルを使う: なし（プログラムの入口）
//
// echo_server <port> [idle_ms]
//   受け取ったバイトを、そのまま送り返す。1 つのスレッドとイベントループで、全部の接続を扱う。
//   起動したら "listening <port>" を標準出力に書く（port 0 なら、カーネルが選んだ番号）。
//   idle_ms（既定 10000）のあいだ何も来ない接続は閉じる。SIGTERM・SIGINT で、全部を片付けて 0 で終わる。
//
// 接続 1 つの状態:
//
//   受信 ──recv──> out（送り返す待ちのバイト）──send──> 送信
//                  out_len が HIGH_WATER（64 KiB）以上 → 読むのを止める（背圧。相手が受け取らないのに読み続けると、
//                                                       out がいくらでも伸びる。p25 の 3 節）
//                  LOW_WATER（16 KiB）未満に減ったら → 読むのを再開する
//
//   見張る events: 読む（止めていなければ）| 書く（out に残りがあるときだけ。いつも書きを見張ると、送信のバッファに
//                  空きがある間ずっと「書ける」と知らされ、CPU を回し続ける）
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <unistd.h>

#include "event_loop.h"

#define HIGH_WATER (64 * 1024)
#define LOW_WATER (16 * 1024)

struct conn {
  int fd;
  char *out;
  size_t out_len;
  size_t out_cap;
  int reading;      // 1 なら読みを見張る（背圧で止めると 0）
  int peer_closed;  // 相手が送り終えた（recv が 0）。out を送り終えたら閉じる
  long idle_timer;
  struct conn *prev, *next;  // 片付けのための、全部の接続のリスト
};

static struct conn *g_conns;
static long g_idle_ms = 10000;

static void on_client(struct loop *loop, int fd, unsigned events, void *arg);
static void on_idle(struct loop *loop, void *arg);

static void close_conn(struct loop *loop, struct conn *c) {
  // 見張りとタイマーを外し、fd を閉じ、リストから抜いて解放する。
  loop_unwatch(loop, c->fd);
  loop_cancel_timer(loop, c->idle_timer);
  close(c->fd);
  if (c->prev) c->prev->next = c->next;
  else g_conns = c->next;
  if (c->next) c->next->prev = c->prev;
  free(c->out);
  free(c);
}

static void update_watch(struct loop *loop, struct conn *c) {
  // 今の状態から、見張る events を決め直す。
  //   例: reading 1、out_len 0 → READ だけ。reading 0（背圧）、out_len 70000 → WRITE だけ
  unsigned events = (c->reading ? LOOP_READ : 0) | (c->out_len > 0 ? LOOP_WRITE : 0);
  loop_watch(loop, c->fd, events, on_client, c);
}

static void reset_idle(struct loop *loop, struct conn *c) {
  loop_cancel_timer(loop, c->idle_timer);
  c->idle_timer = loop_add_timer(loop, g_idle_ms, on_idle, c);
}

static int flush(struct conn *c) {
  // out を、送信のバッファが一杯になる（EAGAIN）か、全部送るまで送る。相手が壊れていたら −1。
  //   例: out_len 100000、send が 65536 を受け取って、次で EAGAIN → 残り 34464 を前に詰めて、0 を返す
  size_t sent = 0;
  while (sent < c->out_len) {
    // MSG_NOSIGNAL: 相手がもう閉じていても、SIGPIPE で殺されずに EPIPE を返させる
    ssize_t n = send(c->fd, c->out + sent, c->out_len - sent, MSG_NOSIGNAL);
    if (n < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      if (errno == EINTR) continue;
      return -1;
    }
    sent += (size_t)n;
  }
  memmove(c->out, c->out + sent, c->out_len - sent);
  c->out_len -= sent;
  return 0;
}

static int read_some(struct conn *c) {
  // 読めるだけ読んで out の後ろに足す（EAGAIN まで、または HIGH_WATER まで）。相手が閉じたら peer_closed。
  // 失敗で −1。
  //   例: 相手が 3000 バイト送った → recv 3000 → out_len += 3000 → 次の recv が EAGAIN → 0 を返す
  for (;;) {
    if (c->out_len >= HIGH_WATER) return 0;  // 背圧: これ以上は読まない（呼び出し元が読みの見張りを止める）
    if (c->out_cap - c->out_len < 16384) {
      size_t cap = c->out_cap == 0 ? 32768 : c->out_cap * 2;
      char *grown = realloc(c->out, cap);
      if (grown == NULL) return -1;
      c->out = grown;
      c->out_cap = cap;
    }
    ssize_t n = recv(c->fd, c->out + c->out_len, c->out_cap - c->out_len, 0);
    if (n > 0) {
      c->out_len += (size_t)n;
      continue;
    }
    if (n == 0) {
      c->peer_closed = 1;
      return 0;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;  // もう読むものがない（ノンブロッキングなので待たない）
    if (errno == EINTR) continue;
    return -1;
  }
}

static void on_client(struct loop *loop, int fd, unsigned events, void *arg) {
  // 接続の fd が読める・書けるときに呼ばれる。
  //
  // 例: 遅い相手（送るだけで、受け取らない）
  //   回 | events | out_len の変化        | reading | 見張る
  //   1  | READ   | 0 → 32768 → … → 65536 | 1 → 0   | WRITE（相手の受信のバッファが一杯で送れない）
  //   …  | （相手が受け取るまで、何も起きない。ほかの接続は普通に動く）
  (void)fd;
  struct conn *c = arg;
  if ((events & LOOP_READ) && c->reading) {
    if (read_some(c) != 0) {
      close_conn(loop, c);
      return;
    }
    reset_idle(loop, c);
  }
  if (c->out_len > 0 && flush(c) != 0) {
    close_conn(loop, c);
    return;
  }
  // 相手が送り終え、こちらも送り終えた → 閉じる
  if (c->peer_closed && c->out_len == 0) {
    close_conn(loop, c);
    return;
  }
  // 背圧: 溜まりすぎたら読むのを止め、減ったら再開する。相手が閉じた後は、もう読まない。
  if (c->out_len >= HIGH_WATER || c->peer_closed) c->reading = 0;
  else if (c->out_len < LOW_WATER) c->reading = 1;
  update_watch(loop, c);
}

static void on_idle(struct loop *loop, void *arg) {
  // idle_ms のあいだ何も来なかった。タイマーはもう呼ばれたので、取り消さないよう番号を消してから閉じる。
  struct conn *c = arg;
  c->idle_timer = 0;
  close_conn(loop, c);
}

static void on_accept(struct loop *loop, int listen_fd, unsigned events, void *arg) {
  // 待っている接続を、受け付けられるだけ受け付ける（EAGAIN まで）。1 回の知らせで、いくつも来ていることがある。
  //   例: 1 万の接続が一度に来る → 1 回の呼び出しで、listen の待ち行列が空になるまで accept4 を繰り返す
  (void)events;
  (void)arg;
  for (;;) {
    // SOCK_NONBLOCK: 受け付けた fd を最初からノンブロッキングにする（fcntl を別に呼ばずに済む）
    int fd = accept4(listen_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0) {
      if (errno == EINTR) continue;
      return;  // EAGAIN（もうない）、または fd が足りない（EMFILE）など。次の知らせでまた試す
    }
    struct conn *c = calloc(1, sizeof *c);
    if (c == NULL) {
      close(fd);
      continue;
    }
    c->fd = fd;
    c->reading = 1;
    c->next = g_conns;
    if (g_conns) g_conns->prev = c;
    g_conns = c;
    c->idle_timer = loop_add_timer(loop, g_idle_ms, on_idle, c);
    update_watch(loop, c);
  }
}

static void on_signal(struct loop *loop, int fd, unsigned events, void *arg) {
  // SIGTERM・SIGINT が来た（signalfd が読める）。ループを止める。片付けは main で行う。
  (void)events;
  (void)arg;
  struct signalfd_siginfo info;
  if (read(fd, &info, sizeof info) > 0) loop_stop(loop);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: echo_server port [idle_ms]\n");
    return 2;
  }
  if (argc > 2) g_idle_ms = atol(argv[2]);

  // 1. listen のソケット。SO_REUSEADDR: 前の実行の接続が TIME_WAIT に残っていても、同じ番号で listen できる
  int listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  int one = 1;
  setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(argv[1])),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  // backlog 4096: 受け付ける前の接続を、カーネルが並べておく数の上限（somaxconn で切られる）
  if (bind(listen_fd, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(listen_fd, 4096) != 0) {
    perror("bind/listen");
    return 1;
  }
  socklen_t len = sizeof addr;
  getsockname(listen_fd, (struct sockaddr *)&addr, &len);

  // 2. SIGTERM・SIGINT を、ハンドラでなく fd から読む（signalfd）。止めておいたシグナルが、fd の「読める」になる。
  //    p23 の self-pipe と同じことを、カーネルがしてくれる。
  sigset_t mask;
  sigemptyset(&mask);
  sigaddset(&mask, SIGTERM);
  sigaddset(&mask, SIGINT);
  sigprocmask(SIG_BLOCK, &mask, NULL);
  int sig_fd = signalfd(-1, &mask, SFD_NONBLOCK | SFD_CLOEXEC);

  struct loop *loop = loop_create();
  loop_watch(loop, listen_fd, LOOP_READ, on_accept, NULL);
  loop_watch(loop, sig_fd, LOOP_READ, on_signal, NULL);
  printf("listening %d\n", ntohs(addr.sin_port));
  fflush(stdout);

  int rc = loop_run(loop);

  // 3. 片付け: 全部の接続を閉じ、ループを消す（ASan のリーク検出で、取りこぼしがないことを確かめる）
  while (g_conns) close_conn(loop, g_conns);
  loop_unwatch(loop, listen_fd);
  loop_unwatch(loop, sig_fd);
  close(listen_fd);
  close(sig_fd);
  loop_destroy(loop);
  return rc == 0 ? 0 : 1;
}
