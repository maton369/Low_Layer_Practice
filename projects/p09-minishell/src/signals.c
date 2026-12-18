// 読む順番 8/10
//   前に読む: src/builtins.c
//   次に読む: src/exec.c
//   このファイルが使う: sigaction（POSIX）
//   このファイルを使う: src/main.c（プロンプトのとき）、src/exec.c（子を待つとき、子の中）
//
// シグナルの扱いを、3 つの場面で切り替える。端末で Ctrl-C を押すと、カーネルは端末の「前面のプロセスグループ」の
// 全員に SIGINT を送る。このシェルはジョブ制御をしないので、シェルと子は同じグループにいて、両方に届く【簡略化】。
//
//   場面               SIGINT（Ctrl-C）                    SIGQUIT（Ctrl-\）
//   プロンプトで待つ    ハンドラ: 印を立てる → read が EINTR → 行を捨てて、プロンプトを出し直す（$? = 130）   無視
//   子を待つ           無視（子だけが終わる。シェルは残る）   無視
//   子の中（exec 前）   既定（終わる）                       既定（終わる。core を出す）
//
// 無視（SIG_IGN）は exec の後も引き継がれるので、子では exec の前に既定（SIG_DFL）に戻す【仕様（execve(2)）】。
// 戻さないと、シェルが起動したコマンドが Ctrl-C で止まらなくなる。
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <string.h>

#include "minishell.h"

// ハンドラとメインの処理が共有する印。sig_atomic_t: 読み書きが 1 回で終わる整数（p08）。
static volatile sig_atomic_t g_interrupted;

static void on_interrupt(int signo) {
  // Ctrl-C で呼ばれる。印を立てるだけ（async-signal-safe でない関数は呼ばない。p08・p23）。
  (void)signo;
  g_interrupted = 1;
}

static void set(int signo, void (*handler)(int)) {
  struct sigaction action;
  memset(&action, 0, sizeof action);
  action.sa_handler = handler;
  sigemptyset(&action.sa_mask);
  // SA_RESTART を付けない: read を EINTR で戻らせ、input.c が「行を捨てる」と分かるようにする。
  action.sa_flags = 0;
  sigaction(signo, &action, NULL);
}

void signals_for_prompt(void) {
  set(SIGINT, on_interrupt);
  set(SIGQUIT, SIG_IGN);
}

void signals_for_waiting(void) {
  set(SIGINT, SIG_IGN);
  set(SIGQUIT, SIG_IGN);
}

void signals_for_child(void) {
  set(SIGINT, SIG_DFL);
  set(SIGQUIT, SIG_DFL);
}

int signals_take_interrupt(void) {
  // Ctrl-C が来ていたら 1 を返し、印を下ろす。
  int was = g_interrupted;
  g_interrupted = 0;
  return was;
}
