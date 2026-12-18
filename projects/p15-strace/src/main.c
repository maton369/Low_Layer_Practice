// 読む順番 2/5
//   前に読む: src/ft_strace.h
//   次に読む: src/trace.c
//   このファイルが使う: fork・ptrace（PTRACE_TRACEME）・raise・execvp（POSIX と Linux）、src/trace.c
//   このファイルを使う: なし（プログラムの入口）
//
// ft_strace [-f] [-c] [--] コマンド [引数…]
//   コマンドを子として起動し、そのシステムコールを標準エラーに 1 行ずつ書く（strace と同じ形）。
//   終了コードは、子の終わり方（終了コードか、128 + シグナルの番号）。
//
// 子の起動の順番（ここが ptrace の約束の中心）:
//
//   ft_strace（親）                          子
//   fork ─────────────────────────────────> ptrace(PTRACE_TRACEME)   「親に追跡してもらう」と宣言する
//                                           raise(SIGSTOP)           自分を止める（親の準備を待つ）
//   waitpid で子の SIGSTOP を待つ <──────── （止まっている）
//   PTRACE_SETOPTIONS で追跡の仕方を決める
//   PTRACE_SYSCALL で子を動かす ──────────> execvp（ここから先の全部のシステムコールで止まる）
//
// 子が自分を止めずに execvp すると、親が PTRACE_SETOPTIONS をする前に execve が終わり、最初のシステムコールを
// 取りこぼす（strace も、同じく子が止まって待つ形をとる【推測（strace のコードは読んでいない）】）。
#define _GNU_SOURCE
#include <errno.h>
#include <getopt.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ptrace.h>
#include <time.h>
#include <unistd.h>

#include "ft_strace.h"

int64_t now_ns(void) {
  // 単調な時計の今の時刻（ナノ秒）。-c の時間に使う。
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static void usage(void) {
  dprintf(2, "usage: ft_strace [-f] [-c] [--] command [args...]\n");
}

int main(int argc, char **argv) {
  struct options opts = {0, 0, NULL};
  // '+': 最初のオプションでない引数で読むのをやめる（"ft_strace ls -l" の -l を自分のものとして読まない。p23）。
  int opt;
  while ((opt = getopt(argc, argv, "+fc")) != -1) {
    if (opt == 'f') opts.follow_forks = 1;
    else if (opt == 'c') opts.summary = 1;
    else {
      usage();
      return 2;
    }
  }
  if (optind >= argc) {
    usage();
    return 2;
  }
  opts.argv = &argv[optind];

  pid_t child = fork();
  if (child < 0) {
    dprintf(2, "ft_strace: fork: %s\n", strerror(errno));
    return 1;
  }
  if (child == 0) {
    // 子: 親（ft_strace）に追跡してもらう。以後、子がシグナルを受けたり、execve したりすると止まり、親が wait で知る。
    if (ptrace(PTRACE_TRACEME, 0, NULL, NULL) != 0) {
      dprintf(2, "ft_strace: ptrace(TRACEME): %s\n", strerror(errno));
      _exit(126);
    }
    // 親が設定を終えるまで止まる。親が PTRACE_SYSCALL で動かすと、ここから戻って execvp へ進む。
    raise(SIGSTOP);
    execvp(opts.argv[0], opts.argv);
    dprintf(2, "ft_strace: exec %s: %s\n", opts.argv[0], strerror(errno));
    _exit(127);
  }
  return trace_child(child, &opts);
}
