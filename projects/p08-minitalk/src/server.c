// 読む順番 2/3（全体の順番と依存は docs/signal_basics.md の「読む順番」）
//   前に読む: src/minitalk.h
//   次に読む: src/client.c
//   このファイルが使う: p02-ft_printf（PID の表示）、p01-libft の ft_putstr_fd
//   このファイルを使う: なし（プログラムの入口）
//
// サーバー: 自分の PID を書き、シグナルで届くビットを 8 個ずつバイトにして標準出力に書く。0x00 のバイトで改行。終わらない。
//
// ハンドラ（シグナルが届いたときに割り込んで動く関数）は、届いたビットと送り主を変数に置くだけにする。
// バイトの組み立て・write・応答の kill は、メインのループで行う。ハンドラの中で使ってよい関数は限られる
// （async-signal-safe。printf や malloc は、割り込まれた処理がロックを持っていると止まりうる。SUBJECT.md の問い 2）。
// この作りでは、メインのループの処理は全部ふつうの処理になり、その制限を気にしなくてよい。
// sigaction・kill・sigsuspend・pid_t は POSIX のもので、-std=c17 では既定で見えないので、POSIX 2008 を使うと宣言する。
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

#include "ft_printf.h"
#include "libft.h"
#include "minitalk.h"

// ハンドラとメインのループが共有する変数。
// volatile: コンパイラに「この変数は、見えない所（ハンドラ）で変わる」と伝え、毎回メモリから読ませる（SUBJECT.md の問い 3）。
// sig_atomic_t: 読み書きが 1 回で終わり、途中で割り込まれない大きさの整数（C17 7.14）。
// g_sender は pid_t だが、ハンドラが動くのは sigsuspend で待っている間だけ（それ以外ではシグナルを止めてある）なので、
// 読んでいる途中に書き換わることはない。
static volatile sig_atomic_t g_bit;       // 届いたビット（0 か 1）
static volatile sig_atomic_t g_received;  // ハンドラが動いたら 1
static volatile pid_t g_sender;           // 送り主の PID

static void on_bit(int sig, siginfo_t *info, void *context) {
  // シグナルが届いたときに、カーネルがこのプロセスの処理を止めて呼ぶ関数。値を置くだけ。
  //   例: クライアント（PID 120）が SIGUSR2 を送った → g_bit = 1、g_sender = 120、g_received = 1
  (void)context;
  g_bit = (sig == SIG_ONE);
  g_sender = info->si_pid;  // SA_SIGINFO を付けたので、送り主の PID が info に入っている
  g_received = 1;
}

static void flush_line(char *buf, size_t *len) {
  // ためたバイトを標準出力に書く（メインのループから呼ぶ。ハンドラからは呼ばない）。
  if (*len > 0 && write(1, buf, *len) < 0) {
    // 書けなくても続ける（サーバーは終わらない仕様）。
  }
  *len = 0;
}

int main(void) {
  // 以下の行ごとの例: クライアント（PID 120）が "A" を送る（0x41 の 8 ビットと、0x00 の 8 ビット）

  // 1. SIGUSR1・SIGUSR2 でハンドラが呼ばれるようにする。SA_SIGINFO で、送り主の PID を受け取る。
  struct sigaction sa;
  sa.sa_sigaction = on_bit;
  sa.sa_flags = SA_SIGINFO;
  sigemptyset(&sa.sa_mask);
  sigaddset(&sa.sa_mask, SIG_ZERO);  // ハンドラが動いている間は、もう一方のシグナルも止める
  sigaddset(&sa.sa_mask, SIG_ONE);
  if (sigaction(SIG_ZERO, &sa, NULL) != 0 || sigaction(SIG_ONE, &sa, NULL) != 0) return 1;

  // 2. ふだんは 2 つのシグナルを止めておく（届いても保留にして、ハンドラを呼ばない）。
  //    待つときだけ sigsuspend で受け付ける。old には止める前の設定（どちらも受け付ける）が入る。
  sigset_t block, old;
  sigemptyset(&block);
  sigaddset(&block, SIG_ZERO);
  sigaddset(&block, SIG_ONE);
  sigprocmask(SIG_BLOCK, &block, &old);

  // 3. 自分の PID を書く。クライアントはこの番号にシグナルを送る。
  ft_printf("%d\n", getpid());

  // 組み立て中のバイトと、受け取ったビットの数。書き出す前のバイトをためる箱。
  unsigned char byte = 0;
  int bits = 0;
  pid_t current = 0;
  char buf[4096];
  size_t len = 0;

  for (;;) {
    // 4. シグナルを受け付けて眠る。届くとハンドラが動き、sigsuspend が戻る（戻ったときは、また止まった状態）。
    //    「受け付けを始める」と「眠る」が 1 つの操作なので、その間に届いて見逃すことがない（pause だと起きうる。問い 4）。
    g_received = 0;
    while (!g_received) sigsuspend(&old);

    // 5. 送り主が変わったら（前のクライアントが途中で終わった、など）、組み立て中のバイトと、改行の前までためていた行を捨てる。
    //    行を捨てないと、壊れた送り方の残りが、次のクライアントの文字列の頭に混ざる（観測で見つけた。docs の 4.2 節）。
    if (g_sender != current) {
      current = g_sender;
      byte = 0;
      bits = 0;
      len = 0;
    }

    // 6. ビットを、バイトの下に押し込む。上のビットから届くので、左にずらしてから足す。
    //    'A' = 0100 0001: 0 → 01 → 010 → 0100 → 01000 → 010000 → 0100000 → 01000001
    byte = (unsigned char)((byte << 1) | g_bit);
    bits++;

    // 7. 8 ビットそろったら 1 バイト。0x00 なら文字列の終わりなので改行を足して書き出す。
    if (bits == 8) {
      if (byte == 0) {
        buf[len++] = '\n';
        flush_line(buf, &len);
      } else {
        buf[len++] = (char)byte;
        if (len == sizeof buf) flush_line(buf, &len);
      }
      byte = 0;
      bits = 0;
    }

    // 8. 受け取ったことを送り主に返す。クライアントはこれを待ってから次のビットを送る。
    //    応答を書き出しの後に返すので、文字列の最後の応答が届いた時点で、出力は書き終わっている。
    if (kill(current, SIG_ACK) != 0) {
      // 送り主がもういない。次のクライアントを待つ。
      current = 0;
      byte = 0;
      bits = 0;
    }
  }
}
