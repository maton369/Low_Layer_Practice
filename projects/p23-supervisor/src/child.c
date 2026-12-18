// 読む順番 4/5
//   前に読む: src/selfpipe.c
//   次に読む: src/main.c
//   このファイルが使う: fork・setpgid・setrlimit・execvp・_exit（POSIX）、clock_gettime
//   このファイルを使う: src/main.c
//
// 子を起動するところと、wait の状態を終了コードに変えるところ。
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "supervisor.h"

int64_t now_ms(void) {
  // 単調な時計（CLOCK_MONOTONIC）の今の時刻（ms）。時計を合わせ直しても戻らないので、期限の計算に使う
  // （CLOCK_REALTIME だと、NTP で時刻が戻ったときに、期限がいつまでも来なくなりうる）。
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

pid_t spawn_child(const struct config *cfg) {
  // 子を 1 つ起動して PID を返す。fork に失敗したら −1（exec の失敗は、子が 127 で終わることで伝わる）。
  //
  // 例: cfg->argv = { "./fail", "3", NULL }、cfg->nofile = 16、監視役の PID 100
  //
  //   プロセス     PID   親    プロセスグループ（pgid）
  //   監視役       100   1     100
  //   子（fork）   101   100   100 → setpgid で 101（自分が先頭の、新しいグループ）
  //                            → setrlimit で fd の上限 16 → execvp で ./fail に置き換わる
  pid_t pid = fork();
  if (pid != 0) {
    // 親（監視役）: pid = 101、または −1（失敗）。
    // 親の側でも setpgid する。子と親のどちらが先に動くかは決まっていないので、親が kill(-101) を送るときに、
    // まだグループができていない、ということを防ぐ（両方で呼ぶのが定石【仕様（setpgid(2) の NOTES）】）。
    // 子がもう exec していると EACCES になるが、そのときはグループはもうできているので無視してよい。
    if (pid > 0) setpgid(pid, pid);
    return pid;
  }

  // ここから子（PID 101）。

  // 自分を先頭に、新しいプロセスグループを作る（pgid 100 → 101）。監視役は kill(-101, SIGTERM) で、
  // 子と、子が起動した孫（同じグループに入る）にまとめて送れる（SUBJECT.md の問い 4）。
  setpgid(0, 0);

  // fd の上限（ソフトとハード）を 16 にする。exec の後も引き継がれる【仕様（setrlimit(2)）】。
  if (cfg->nofile > 0) {
    struct rlimit limit = {(rlim_t)cfg->nofile, (rlim_t)cfg->nofile};
    if (setrlimit(RLIMIT_NOFILE, &limit) != 0) {
      dprintf(2, "supervisor: setrlimit: %s\n", strerror(errno));
      _exit(126);
    }
  }

  // 監視役が受けるために付けたハンドラは、exec で既定（SIG_DFL）に戻る【仕様（execve(2)）】。
  // self-pipe の fd は FD_CLOEXEC なので、exec で閉じる。
  execvp(cfg->argv[0], cfg->argv);

  // exec から戻ってきたのは失敗（コマンドがない、など）。シェルと同じく 127 で終わる（p07）。
  // exit ではなく _exit: exit は stdio のバッファを書き出し、atexit の処理を走らせる。それらは親から写した
  // ものなので、子で走らせると二重に書き出しうる。
  dprintf(2, "supervisor: exec %s failed\n", cfg->argv[0]);
  _exit(127);
}

int status_to_exit_code(int wait_status) {
  // waitpid が返した状態を、シェルと同じ形の終了コードにする。
  //   例: exit(3) で終わった    → WIFEXITED、WEXITSTATUS = 3      → 3
  //       SIGTERM（15）で終わった → WIFSIGNALED、WTERMSIG = 15     → 128 + 15 = 143
  if (WIFEXITED(wait_status)) return WEXITSTATUS(wait_status);
  if (WIFSIGNALED(wait_status)) return 128 + WTERMSIG(wait_status);
  return 1;
}
