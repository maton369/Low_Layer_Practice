// 読む順番 1/3（全体の順番と依存は docs/signal_basics.md の「読む順番」）
//   前に読む: docs/signal_basics.md
//   次に読む: src/server.c
//   このファイルが使う: なし
//   このファイルを使う: src/server.c、src/client.c
//
// p08-minitalk のサーバーとクライアントで共通の決まり。
//
// 1 バイトを、上のビット（7 番目）から順に 8 回のシグナルで送る。0 のビットは SIGUSR1、1 のビットは SIGUSR2。
// サーバーは 1 ビットを受け取るたびに、送り主に SIGUSR1 を 1 回返す（確認応答）。
//
//   例: 'A' = 0x41 = 0100 0001
//
//   ビット     7      6      5      4      3      2      1      0
//   値         0      1      0      0      0      0      0      1
//   送る       USR1   USR2   USR1   USR1   USR1   USR1   USR1   USR2
//   応答       USR1   USR1   USR1   USR1   USR1   USR1   USR1   USR1     ← サーバー → クライアント
//
// 文字列の最後に 0x00（8 回の USR1）を送り、サーバーはそれを受け取ったら改行を書く。
#ifndef MINITALK_H
#define MINITALK_H

#include <signal.h>

#define SIG_ZERO SIGUSR1
#define SIG_ONE SIGUSR2
#define SIG_ACK SIGUSR1

#endif
