// 読む順番 3/5
//   前に読む: src/main.c
//   次に読む: src/format.c
//   このファイルが使う: ptrace・waitpid（Linux）、src/format.c、src/stats.c
//   このファイルを使う: src/main.c
//
// 追跡のループ。子が止まるたびに waitpid で起き、なぜ止まったかを見て、書いてから PTRACE_SYSCALL で動かす。
//
//   子が止まる理由（waitpid の status）        判定                                   する事
//   システムコールの入口・出口                 WSTOPSIG == SIGTRAP | 0x80（TRACESYSGOOD） 入口: 番号と引数を取っておく
//                                                                                    出口: 戻り値と合わせて 1 行書く
//   execve が成功した                          status >> 8 == SIGTRAP | EXEC << 8       何もしない（出口の止まりで書く）
//   fork・vfork・clone した（-f）               status >> 8 == SIGTRAP | FORK 等 << 8    何もしない（新しい子は自動で追跡される）
//   シグナルが届いた                           それ以外の WSTOPSIG                      "--- SIGxxx ---" を書き、そのシグナルを渡して動かす
//   終わった                                   WIFEXITED・WIFSIGNALED                   "+++ exited with n +++" など
//
// 入口と出口の区別は PTRACE_GET_SYSCALL_INFO（Linux 5.3 から）でカーネルに聞く。ほかの方法（自分で入口・出口を
// 交互に数える、arm64 の x7 を見る）は docs/strace_basics.md 2 節。
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <linux/ptrace.h>  // struct ptrace_syscall_info（glibc 2.43 の sys/ptrace.h にはない）

#include "ft_strace.h"

// 追跡しているプロセスの表。-f でなければ 1 つだけ。
static struct tracee *g_tracees;
static size_t g_count;

static struct tracee *find_or_add(pid_t pid, int started) {
  // pid の状態を返す。なければ足す（-f で、新しい子の最初の止まりを見たとき）。
  //   例: 表 { 100 }、pid 205 → 表 { 100, 205 }、205 は started（fork した子は、親の execve の後なので）
  for (size_t i = 0; i < g_count; i++)
    if (g_tracees[i].pid == pid) return &g_tracees[i];
  struct tracee *grown = realloc(g_tracees, (g_count + 1) * sizeof *grown);
  if (grown == NULL) return NULL;
  g_tracees = grown;
  struct tracee *t = &g_tracees[g_count++];
  memset(t, 0, sizeof *t);
  t->pid = pid;
  t->started = started;
  return t;
}

static void forget(pid_t pid) {
  // 終わったプロセスを表から消す（最後の要素で埋める）。
  for (size_t i = 0; i < g_count; i++) {
    if (g_tracees[i].pid == pid) {
      g_tracees[i] = g_tracees[--g_count];
      return;
    }
  }
}

static void print_prefix(pid_t pid, const struct options *opts) {
  // -f のときは、どのプロセスの行か分かるように "[pid 205] " を付ける（strace と同じ）。
  if (opts->follow_forks) dprintf(2, "[pid %5d] ", (int)pid);
}

static void on_syscall_stop(struct tracee *t, const struct options *opts, struct stats *stats) {
  // システムコールの入口か出口で止まった。PTRACE_GET_SYSCALL_INFO で、どちらか・番号・引数・戻り値を聞く。
  //
  // 例: 子が write(1, "hi\n", 3) をした
  //   止まり | info.op   | する事
  //   1 回目 | ENTRY     | entry_nr = 64（aarch64 の write）、entry_args = { 1, 0xaaaa…, 3, … }、時刻を取っておく
  //   2 回目 | EXIT      | rval = 3 → 'write(1, "hi\n", 3) = 3' を書く
  struct ptrace_syscall_info info;
  long size = ptrace(PTRACE_GET_SYSCALL_INFO, t->pid, (void *)sizeof info, &info);
  if (size <= 0) return;

  if (info.op == PTRACE_SYSCALL_INFO_ENTRY) {
    t->entry_nr = info.entry.nr;
    for (int i = 0; i < 6; i++) t->entry_args[i] = info.entry.args[i];
    t->entry_ns = now_ns();
    // 子は raise(SIGSTOP) から戻ってから execve するまでにも、いくつかシステムコールをする（kill の出口など）。
    // それは ft_strace 自身の準備なので、execve の入口までは書かない。
    if (!t->started && strcmp(syscall_name(info.entry.nr), "execve") == 0) t->started = 1;
    if (!t->started) return;
    // exit_group と exit には出口がない（プロセスがそのまま終わる）。strace と同じく、入口で " = ?" として書く。
    const char *name = syscall_name(info.entry.nr);
    if (strcmp(name, "exit_group") == 0 || strcmp(name, "exit") == 0) {
      // -c では数えない。出口がないので時間が測れず、strace -c も数えない
      // 【観測（tests の 5 で、strace -c の total が 1 つ少なかった）】。
      if (!opts->summary) {
        print_prefix(t->pid, opts);
        print_syscall(t->pid, t->entry_nr, t->entry_args, INT64_MIN);
      }
    }
    // execve は、入口で行を作っておく（ft_strace.h の execve_line）。
    if (strcmp(name, "execve") == 0 && !opts->summary)
      format_call(t->pid, t->entry_nr, t->entry_args, 0, t->execve_line, sizeof t->execve_line);
    return;
  }
  if (info.op != PTRACE_SYSCALL_INFO_EXIT || !t->started) return;

  // 出口: 戻り値（エラーなら −errno。例: openat が ENOENT → −2）。
  int64_t ret = info.exit.rval;
  if (opts->summary) {
    stats_add(stats, t->entry_nr, ret, now_ns() - t->entry_ns);
  } else if (strcmp(syscall_name(t->entry_nr), "execve") == 0) {
    char result[128];
    format_return(t->entry_nr, ret, result, sizeof result);
    print_prefix(t->pid, opts);
    print_line(t->execve_line, result);
  } else {
    print_prefix(t->pid, opts);
    print_syscall(t->pid, t->entry_nr, t->entry_args, ret);
  }
}

int trace_child(pid_t child, const struct options *opts) {
  // child を最後まで追跡し、その終わり方を返す（終了コード、または 128 + シグナルの番号）。
  int status;
  // 1. 子が raise(SIGSTOP) で止まるのを待つ（main.c の図）。
  if (waitpid(child, &status, 0) < 0 || !WIFSTOPPED(status)) {
    dprintf(2, "ft_strace: child did not stop\n");
    return 1;
  }
  // 2. 追跡の仕方を決める。
  //   TRACESYSGOOD: システムコールの止まりを SIGTRAP | 0x80 にして、ふつうの SIGTRAP（ブレークポイントなど）と区別する
  //   TRACEEXEC:    execve の成功を「イベントの止まり」にする（付けないと、ふつうの SIGTRAP が子に送られる）
  //   EXITKILL:     ft_strace が先に終わったら、子も殺す（追跡されたまま止まった子を残さない）
  //   TRACEFORK・VFORK・CLONE（-f）: 子が作った子も自動で追跡する
  long options = PTRACE_O_TRACESYSGOOD | PTRACE_O_TRACEEXEC | PTRACE_O_EXITKILL;
  if (opts->follow_forks) options |= PTRACE_O_TRACEFORK | PTRACE_O_TRACEVFORK | PTRACE_O_TRACECLONE;
  if (ptrace(PTRACE_SETOPTIONS, child, NULL, (void *)options) != 0) {
    dprintf(2, "ft_strace: ptrace(SETOPTIONS): %s\n", strerror(errno));
    return 1;
  }
  if (find_or_add(child, 0) == NULL) return 1;

  struct stats *stats = calloc(1, sizeof *stats);
  if (stats == NULL) return 1;
  int exit_code = 1;

  // 3. 子を「次のシステムコールの入口か出口まで」動かす。以後、止まるたびにここへ戻る。
  ptrace(PTRACE_SYSCALL, child, NULL, NULL);
  for (;;) {
    // __WALL: スレッド（clone で作ったもの）も待つ。-f でなければ子は 1 つだけ。
    pid_t pid = waitpid(-1, &status, __WALL);
    if (pid < 0) break;  // ECHILD: 追跡しているプロセスが全部終わった

    if (WIFEXITED(status) || WIFSIGNALED(status)) {
      int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
      if (!opts->summary || pid == child) {
        print_prefix(pid, opts);
        if (WIFEXITED(status))
          dprintf(2, "+++ exited with %d +++\n", WEXITSTATUS(status));
        else
          dprintf(2, "+++ killed by SIG%s +++\n", sigabbrev_np(WTERMSIG(status)));
      }
      if (pid == child) exit_code = code;
      forget(pid);
      continue;
    }
    if (!WIFSTOPPED(status)) continue;

    // -f で新しく現れたプロセスは、表に足す（fork した子の最初の止まりは SIGSTOP）。
    struct tracee *t = find_or_add(pid, 1);
    if (t == NULL) break;
    int stop_signal = WSTOPSIG(status);
    int event = status >> 16;  // PTRACE_EVENT_xxx（イベントの止まりのときだけ 0 以外）
    int deliver = 0;           // 動かすときに子に渡すシグナル（0 なら渡さない）

    if (stop_signal == (SIGTRAP | 0x80)) {
      on_syscall_stop(t, opts, stats);
    } else if (event != 0) {
      // execve・fork などのイベント。何も渡さずに動かす。
    } else if (stop_signal == SIGSTOP && !t->entry_ns && t->started && pid != child) {
      // -f の新しい子の、追跡が始まったときの SIGSTOP。子に渡すと、子が本当に止まってしまうので渡さない。
    } else {
      // ふつうのシグナルが届いた（シグナル配達の止まり）。書いてから、そのシグナルを渡して動かす。
      // 渡さないと、子はそのシグナルを受け取らなかったことになる（ptrace でシグナルを握りつぶせる）。
      if (t->started && !opts->summary) {
        print_prefix(pid, opts);
        dprintf(2, "--- SIG%s ---\n", sigabbrev_np(stop_signal));
      }
      deliver = stop_signal;
    }
    ptrace(PTRACE_SYSCALL, pid, NULL, (void *)(long)deliver);
  }

  if (opts->summary) stats_print(stats);
  free(stats);
  free(g_tracees);
  return exit_code;
}
