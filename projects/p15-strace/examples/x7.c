// 読む順番: 前 docs/strace_basics.md の 2 節 → このファイル → 次 cost.c
// 使う: ptrace（PTRACE_GETREGSET・NT_PRSTATUS）、arm64 のレジスタ（struct user_pt_regs）
//
// arm64 の Linux は、システムコールの止まりで、子の x7 を入口なら 0、出口なら 1 に書き換えて追跡する側に見せ、
// 動かす前に元の値に戻す（Linux 7.0 の arch/arm64/kernel/ptrace.c の ptrace_save_reg）。それを確かめる。
//
//   子: x7 = 0x1234 にしてから、svc で getpid（x8 = 172）を呼び、戻った後の x7 を親に終了コードで知らせる
//   親: 入口と出口の止まりで、x0・x7・x8 を読んで表示する
#define _GNU_SOURCE
#include <elf.h>
#include <signal.h>
#include <stdio.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <asm/ptrace.h>

static void child(void) {
  ptrace(PTRACE_TRACEME, 0, NULL, NULL);
  raise(SIGSTOP);
  // x7 に印を入れ、getpid（番号 172）を svc で直接呼ぶ。戻った後の x7 を読む。
  register long x8 __asm__("x8") = 172;
  register long x7 __asm__("x7") = 0x1234;
  register long x0 __asm__("x0");
  __asm__ volatile("svc #0" : "=r"(x0), "+r"(x7) : "r"(x8) : "memory");
  _exit(x7 == 0x1234 ? 0 : 1);
}

int main(void) {
  pid_t pid = fork();
  if (pid == 0) child();
  int status;
  waitpid(pid, &status, 0);
  ptrace(PTRACE_SETOPTIONS, pid, NULL, (void *)PTRACE_O_TRACESYSGOOD);
  ptrace(PTRACE_SYSCALL, pid, NULL, NULL);
  for (;;) {
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) {
      printf("子が svc の後に読んだ x7 は %s（終了コード %d）\n", WEXITSTATUS(status) == 0 ? "0x1234 のまま" : "変わっていた",
             WEXITSTATUS(status));
      return 0;
    }
    if (WSTOPSIG(status) == (SIGTRAP | 0x80)) {
      struct user_pt_regs regs;
      struct iovec io = {&regs, sizeof regs};
      // NT_PRSTATUS: 汎用レジスタ一式（x0〜x30・sp・pc・pstate）を読む【仕様（ptrace(2) の PTRACE_GETREGSET）】
      ptrace(PTRACE_GETREGSET, pid, (void *)NT_PRSTATUS, &io);
      if (regs.regs[8] == 172)
        printf("getpid の止まり: x7 = %llu（0 = 入口、1 = 出口）、x8 = %llu、x0 = %llu\n",
               (unsigned long long)regs.regs[7], (unsigned long long)regs.regs[8], (unsigned long long)regs.regs[0]);
    }
    ptrace(PTRACE_SYSCALL, pid, NULL, NULL);
  }
}
