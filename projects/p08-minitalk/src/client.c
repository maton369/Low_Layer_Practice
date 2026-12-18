// 読む順番 3/3（全体の順番と依存は docs/signal_basics.md の「読む順番」）
//   前に読む: src/server.c
//   次に読む: なし（p08 はここで終わり。学習の順番の次は p44-git_history）
//   このファイルが使う: p01-libft の ft_isdigit・ft_putstr_fd・ft_strlen
//   このファイルを使う: なし（プログラムの入口）
//
// クライアント: client <server の PID> <文字列>。文字列の各バイトと最後の 0x00 を、1 ビットずつシグナルで送る。
// 1 ビット送るたびに、サーバーの応答（SIGUSR1）を待ってから次を送る。
//
// 応答を待たないと、ビットを取りこぼす。カーネルは、まだハンドラを呼んでいない同じ種類のシグナルを 1 つの印（保留中）
// としてしか覚えていない（数を数えない）。サーバーが処理する前に同じシグナルを 2 回送ると、1 回にまとめられる（問い 1）。
// sigaction・kill・sigsuspend・pid_t は POSIX のもので、-std=c17 では既定で見えないので、POSIX 2008 を使うと宣言する。
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <limits.h>
#include <unistd.h>

#include "libft.h"
#include "minitalk.h"

static volatile sig_atomic_t g_ack;  // サーバーの応答が届いたら 1（ハンドラが置き、メインが 0 に戻す）

static void on_ack(int sig) {
  // サーバーの応答。印を置くだけ。
  (void)sig;
  g_ack = 1;
}

static pid_t parse_pid(const char *s) {
  // 正の 10 進数だけを受け付ける。数字以外があるか、0 以下か、大きすぎれば −1。
  //   "120" → 120、"abc" → −1、"0" → −1（0 に kill すると、自分のプロセスグループ全体に送ってしまう）
  long value = 0;
  if (*s == '\0') return -1;
  for (; *s != '\0'; s++) {
    if (!ft_isdigit(*s)) return -1;
    value = value * 10 + (*s - '0');
    if (value > INT_MAX) return -1;
  }
  return value > 0 ? (pid_t)value : -1;
}

static int send_byte(pid_t server, unsigned char byte, const sigset_t *wait_mask) {
  // 1 バイトを、上のビットから 8 回送る。失敗したら −1。
  //
  // 以下の行ごとの例: byte = 'A' = 0x41 = 0100 0001
  //   bit 7: (0x41 >> 7) & 1 = 0 → SIGUSR1 → 応答を待つ
  //   bit 6: (0x41 >> 6) & 1 = 1 → SIGUSR2 → 応答を待つ
  //   …
  //   bit 0: 1 → SIGUSR2 → 応答を待つ
  for (int bit = 7; bit >= 0; bit--) {
    // 応答の印を下ろしてから送る（送る前に下ろさないと、前の応答の印と区別できない）。
    g_ack = 0;
    int sig = ((byte >> bit) & 1) ? SIG_ONE : SIG_ZERO;

    // kill はシグナルを送るシステムコール（名前に反して、止めるとは限らない）。失敗はサーバーがいないなど。
    if (kill(server, sig) != 0) return -1;

    // 応答を受け付けて眠る。応答が届くとハンドラが g_ack = 1 にし、sigsuspend が戻る。
    // ふだんは応答のシグナルを止めてあるので、kill の直後に応答が届いても保留になり、見逃さない。
    while (!g_ack) sigsuspend(wait_mask);
  }
  return 0;
}

int main(int argc, char **argv) {
  // 以下の行ごとの例: client 120 "A"

  // 引数の検査。
  if (argc != 3) {
    ft_putstr_fd("usage: client <server pid> <message>\n", 2);
    return 1;
  }
  pid_t server = parse_pid(argv[1]);
  if (server < 0) {
    ft_putstr_fd("client: invalid pid\n", 2);
    return 1;
  }

  // 応答（SIGUSR1）でハンドラが呼ばれるようにする。
  struct sigaction sa;
  sa.sa_handler = on_ack;
  sa.sa_flags = 0;
  sigemptyset(&sa.sa_mask);
  if (sigaction(SIG_ACK, &sa, NULL) != 0) return 1;

  // ふだんは応答を止めておき、待つときだけ受け付ける（サーバーと同じ形）。
  sigset_t block, old;
  sigemptyset(&block);
  sigaddset(&block, SIG_ACK);
  sigprocmask(SIG_BLOCK, &block, &old);

  // 各バイトを送る。文字は unsigned char として扱う（UTF-8 の 0x80 以上のバイトも 8 ビットのまま送る）。
  //   "A" → 0x41 の 8 ビット
  const unsigned char *msg = (const unsigned char *)argv[2];
  size_t len = ft_strlen(argv[2]);
  for (size_t i = 0; i < len; i++)
    if (send_byte(server, msg[i], &old) != 0) {
      ft_putstr_fd("client: cannot send to server\n", 2);
      return 1;
    }

  // 最後に 0x00 を送る。サーバーはこれで改行を書く。
  if (send_byte(server, 0, &old) != 0) {
    ft_putstr_fd("client: cannot send to server\n", 2);
    return 1;
  }
  return 0;
}
