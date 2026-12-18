// 読む順番 1/5（全体の順番と前提は docs/strace_basics.md の「読む順番」）
//   前に読む: docs/strace_basics.md
//   次に読む: src/main.c
//   このファイルが使う: なし
//   このファイルを使う: src/ のすべての .c
//
// 追跡する側（tracer、この ft_strace）が持つ状態の型。追跡される側（tracee）は、プロセスごとに 1 つの
// struct tracee で表す（-f のときは複数）。
#ifndef FT_STRACE_H
#define FT_STRACE_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

// 引数から決まる設定。
//   例: ft_strace -f -c -- ./prog a → follow_forks 1、summary 1、argv → { "./prog", "a", NULL }
struct options {
  int follow_forks;  // -f: fork・vfork・clone した子も追う
  int summary;       // -c: 1 行ずつ書かず、最後にシステムコールごとの集計を書く
  char **argv;
};

// 追跡しているプロセス 1 つの状態。
//   pid           プロセスの番号
//   started       execve の入口を見たら 1（それより前の、fork した直後の止まりは表示しない）
//   entry_nr      入口で見たシステムコールの番号（出口で、名前と引数を書くのに使う）
//   entry_args    入口で見た 6 つの引数（x0〜x5）
//   entry_ns      入口の時刻（-c の時間）
//   execve_line   execve だけは、入口で "execve(…)" を作っておく。成功すると子のメモリが新しいプログラムに
//                 置き換わり、出口ではパスや argv の文字列をもう読めないため
struct tracee {
  pid_t pid;
  int started;
  uint64_t entry_nr;
  uint64_t entry_args[6];
  int64_t entry_ns;
  char execve_line[2048];
};

// -c の集計: システムコールの番号ごとの回数・エラーの回数・時間の合計。
#define MAX_SYSCALL_NR 1024
struct stats {
  long calls[MAX_SYSCALL_NR];
  long errors[MAX_SYSCALL_NR];
  int64_t total_ns[MAX_SYSCALL_NR];
};

// main.c
int64_t now_ns(void);

// trace.c: 子を追跡し、子（最初の子）の終わり方を、シェルと同じ形の終了コードで返す。
int trace_child(pid_t child, const struct options *opts);

// format.c: システムコール 1 つを "name(引数…) = 戻り値" の形にする。
const char *syscall_name(uint64_t nr);
void format_call(pid_t pid, uint64_t nr, const uint64_t args[6], int64_t ret, char *buffer, size_t cap);
void format_return(uint64_t nr, int64_t ret, char *buffer, size_t cap);
void print_syscall(pid_t pid, uint64_t nr, const uint64_t args[6], int64_t ret);
void print_line(const char *call, const char *result);

// stats.c
void stats_add(struct stats *s, uint64_t nr, int64_t ret, int64_t elapsed_ns);
void stats_print(const struct stats *s);

#endif
