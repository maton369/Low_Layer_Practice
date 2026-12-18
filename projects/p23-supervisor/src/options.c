// 読む順番 2/5
//   前に読む: src/supervisor.h
//   次に読む: src/selfpipe.c
//   このファイルが使う: getopt（POSIX）、strtol
//   このファイルを使う: src/main.c
//
// 引数を読んで struct config を埋める。プロセスの状態には触らない（読むだけ）。
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "supervisor.h"

static int parse_long(const char *text, long min, long *out) {
  // 10 進の整数を読む。全部が数字で、min 以上なら *out に入れて 0。それ以外は −1。
  //   例: text = "2000"、min = 0 → *out = 2000、0 を返す
  //       text = "2s" → 読み残し "s" があるので −1
  char *end;
  errno = 0;
  long value = strtol(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0' || value < min) return -1;
  *out = value;
  return 0;
}

static void usage(void) {
  dprintf(2, "usage: supervisor [-r no|on-failure|always] [-n max] [-d delay_ms] [-t stop_ms] [-f nofile] [-s] -- command [args...]\n");
}

int parse_options(int argc, char **argv, struct config *cfg) {
  // argv を読んで cfg を埋める。成功で 0、誤り（不明な印・不正な値・コマンドなし）で使い方を書いて −1。
  //
  // 例: argv = { "supervisor", "-r", "always", "-n", "2", "--", "./fail", "0", NULL }（argc = 8）
  //   cfg          前（既定）            後
  //   policy       RESTART_ON_FAILURE    RESTART_ALWAYS
  //   max_restarts 5                     2
  //   argv         NULL                  &argv[6] → { "./fail", "0", NULL }
  cfg->policy = RESTART_ON_FAILURE;
  cfg->max_restarts = 5;
  cfg->delay_ms = 100;
  cfg->stop_ms = 2000;
  cfg->nofile = -1;
  cfg->subreaper = 0;
  cfg->argv = NULL;

  // optstring の先頭の '+': 最初のオプションでない引数で読むのをやめる（glibc の getopt は、既定では引数を
  // 並べ替えて、コマンドの後ろの "-c" まで監視役のオプションとして読んでしまう【環境（glibc の getopt(3)）】）。
  //   "r:" の ':' は「値を取る」。'-s' だけは値を取らない
  int opt;
  long value;
  while ((opt = getopt(argc, argv, "+r:n:d:t:f:s")) != -1) {
    // 1 回目: opt = 'r'、optarg = "always"。2 回目: opt = 'n'、optarg = "2"。"--" で −1 が返り、optind = 6
    switch (opt) {
      case 'r':
        if (strcmp(optarg, "no") == 0) cfg->policy = RESTART_NO;
        else if (strcmp(optarg, "on-failure") == 0) cfg->policy = RESTART_ON_FAILURE;
        else if (strcmp(optarg, "always") == 0) cfg->policy = RESTART_ALWAYS;
        else { usage(); return -1; }
        break;
      case 'n':
        if (parse_long(optarg, 0, &value) != 0 || value > 1000000) { usage(); return -1; }
        cfg->max_restarts = (int)value;
        break;
      case 'd':
        if (parse_long(optarg, 0, &cfg->delay_ms) != 0) { usage(); return -1; }
        break;
      case 't':
        if (parse_long(optarg, 0, &cfg->stop_ms) != 0) { usage(); return -1; }
        break;
      case 'f':
        // 0 は「何も開けない」になり、exec の後のプログラムがすぐ壊れるので、1 以上だけを受け付ける。
        if (parse_long(optarg, 1, &cfg->nofile) != 0) { usage(); return -1; }
        break;
      case 's':
        cfg->subreaper = 1;
        break;
      default:  // getopt が、知らない印や値の抜けを標準エラーに書いて '?' を返した
        usage();
        return -1;
    }
  }
  // optind = 6 → argv[6] = "./fail" から後がコマンド。何も残っていなければ誤り。
  if (optind >= argc) {
    usage();
    return -1;
  }
  cfg->argv = &argv[optind];
  return 0;
}
