// 読む順番 5/5
//   前に読む: src/child.c
//   次に読む: なし（tests/run_tests.sh で動きを確かめる）
//   このファイルが使う: src/options.c、src/selfpipe.c、src/child.c、poll・waitpid・kill（POSIX）、prctl（Linux）
//   このファイルを使う: なし（プログラムの入口）
//
// 監視役のメインのループ。待つ出来事は 2 種類だけ:
//   1. シグナル（self-pipe に 1 バイト届く）: SIGCHLD → 終わった子を回収する。SIGTERM・SIGINT → 止め始める
//   2. 時刻（poll の時間切れ）: 再起動の時刻 → 子を起動する。SIGKILL の期限 → 子のグループに SIGKILL
// 状態（struct state）を書き換えるのは、このファイルの関数だけ。ハンドラ（selfpipe.c）は状態に触らない。
//
// 例（このファイルの行ごとのコメントで使う）: supervisor -r on-failure -n 3 -d 100 -- ./fail 3
//
//   時刻 ms   出来事                        child_pid  restarts  restart_at_ms  記録
//   0         起動                          101        0         −1             start pid=101
//   2         SIGCHLD（101 が exit(3)）      0          0         102            exit pid=101 code=3
//   102       時間切れ（再起動の時刻）       102        1         −1             restart 1/3、start pid=102
//   104       SIGCHLD                       0          1         204            exit pid=102 code=3
//   …（3 回目の再起動の子 104 まで同じ）
//   306       SIGCHLD（104 が exit(3)）      0          3         −1             exit …、giving up after 3 restarts
//   306       監視役が 3 で終わる
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "supervisor.h"

// 監視役が終わるときの印。main のループは、finished が 1 になったら exit_code で終わる。
static int g_finished;
static int g_exit_code;

static void finish(int exit_code) {
  g_finished = 1;
  g_exit_code = exit_code;
}

static void start_child(const struct config *cfg, struct state *st) {
  // 子を起動して child_pid に入れる。fork できなければ、監視役も失敗で終わる（再起動を続けても直らないため）。
  //   例: 時刻 102 → child_pid 0 → 102、restart_at_ms 102 → −1
  pid_t pid = spawn_child(cfg);
  if (pid < 0) {
    dprintf(2, "supervisor: fork: %s\n", strerror(errno));
    finish(1);
    return;
  }
  st->child_pid = pid;
  st->restart_at_ms = -1;
  dprintf(2, "supervisor: start pid=%d\n", (int)pid);
}

static void on_child_exit(const struct config *cfg, struct state *st, pid_t pid, int wait_status) {
  // 監視している子（child_pid）が終わったときの判断: 止めている途中なら終わる。そうでなければ、方針と回数で
  // 再起動の予定を入れるか、あきらめるか、そのまま終わる。
  //
  // 例: 時刻 2、pid 101 が exit(3)、restarts 0、max 3、方針 on-failure
  //   last_status 0 → 3、child_pid 101 → 0、失敗なので再起動する、0 < 3 なので restart_at_ms = 2 + 100 = 102
  st->last_status = status_to_exit_code(wait_status);
  st->child_pid = 0;
  if (WIFSIGNALED(wait_status))
    dprintf(2, "supervisor: exit pid=%d signal=%d\n", (int)pid, WTERMSIG(wait_status));
  else
    dprintf(2, "supervisor: exit pid=%d code=%d\n", (int)pid, st->last_status);

  // 止めている途中なら、子が終わったので監視役も終わる（期限の SIGKILL の予定も要らない）。
  if (st->stopping) {
    finish(st->last_status);
    return;
  }

  int failed = st->last_status != 0;
  int want_restart = cfg->policy == RESTART_ALWAYS || (cfg->policy == RESTART_ON_FAILURE && failed);
  if (!want_restart) {
    finish(st->last_status);
    return;
  }
  if (st->restarts >= cfg->max_restarts) {
    // 例: 時刻 306、restarts 3 = max 3 → あきらめる
    dprintf(2, "supervisor: giving up after %d restarts\n", st->restarts);
    finish(st->last_status);
    return;
  }
  // すぐに起動し直さず、delay_ms だけ待つ。起動してすぐ落ちる子を、CPU を使い切る速さで起動し続けないため
  // （SUBJECT.md の問い 5）。
  st->restart_at_ms = now_ms() + cfg->delay_ms;
}

static void reap_children(const struct config *cfg, struct state *st) {
  // 終わった子を全部回収する。SIGCHLD は、2 つの子が続けて終わっても 1 回にまとめられることがあるので、
  // 「SIGCHLD 1 回につき 1 つ」ではなく、回収できるものがなくなるまで繰り返す（p08 の保留中のシグナル）。
  //
  // 例（-s あり）: 子 101 と、子が残した孫 205 が両方終わっていた
  //   回 | waitpid の戻り値 | 何をするか
  //   1  | 205              | child_pid（101）ではない → reaped orphan pid=205
  //   2  | 101              | on_child_exit
  //   3  | 0                | まだ動いている子はいるが、終わったものはない → 止める
  //   （子が 1 つもいなければ −1 と ECHILD で止める）
  for (;;) {
    int wait_status;
    pid_t pid = waitpid(-1, &wait_status, WNOHANG);
    if (pid <= 0) return;
    if (pid == st->child_pid)
      on_child_exit(cfg, st, pid, wait_status);
    else
      dprintf(2, "supervisor: reaped orphan pid=%d\n", (int)pid);
  }
}

static void begin_stop(const struct config *cfg, struct state *st) {
  // SIGTERM・SIGINT を受けた: 再起動の予定を消し、子のグループに SIGTERM を送り、SIGKILL の期限を決める。
  //
  // 例: 子 101（グループ 101）が動いている、時刻 300、stop_ms 2000
  //   stopping 0 → 1、restart_at_ms → −1、kill(-101, SIGTERM)、kill_at_ms = 2300
  if (st->stopping) return;  // 2 回目の SIGTERM は無視する（期限はもう決まっている）
  st->stopping = 1;
  st->restart_at_ms = -1;
  // 子がいない（再起動の待ちの間）なら、送る相手がいないので、最後の子の終わり方で終わる。
  if (st->child_pid == 0) {
    finish(st->last_status);
    return;
  }
  // kill の pid に −101 を渡すと、プロセスグループ 101 の全員に送る【仕様（kill(2)）】。
  kill(-st->child_pid, SIGTERM);
  dprintf(2, "supervisor: stopping: SIGTERM sent to group %d\n", (int)st->child_pid);
  st->kill_at_ms = now_ms() + cfg->stop_ms;
}

static int next_timeout_ms(const struct state *st) {
  // poll の待ち時間: 一番近い予定（再起動・SIGKILL）までの ms。予定がなければ −1（いつまでも待つ）。
  //   例: 時刻 2、restart_at_ms 102、kill_at_ms −1 → 100
  int64_t next = -1;
  if (st->restart_at_ms >= 0) next = st->restart_at_ms;
  if (st->kill_at_ms >= 0 && (next < 0 || st->kill_at_ms < next)) next = st->kill_at_ms;
  if (next < 0) return -1;
  int64_t wait = next - now_ms();
  if (wait < 0) wait = 0;
  if (wait > 60000) wait = 60000;  // int に収める。遠い予定でも 1 分ごとに起きて測り直す
  return (int)wait;
}

static void run_due_timers(const struct config *cfg, struct state *st) {
  // 予定の時刻が来ていれば実行する。
  int64_t now = now_ms();
  if (st->kill_at_ms >= 0 && now >= st->kill_at_ms && st->child_pid != 0) {
    // 例: 時刻 2300、子 101 がまだ終わらない（SIGTERM を無視した）→ kill(-101, SIGKILL)
    // SIGKILL は、無視も捕まえることもできない【仕様（signal(7)）】。子は必ず終わり、SIGCHLD が届く。
    kill(-st->child_pid, SIGKILL);
    dprintf(2, "supervisor: stopping: SIGKILL sent to group %d\n", (int)st->child_pid);
    st->kill_at_ms = -1;
  }
  if (st->restart_at_ms >= 0 && now >= st->restart_at_ms && !st->stopping) {
    // 例: 時刻 102 → restarts 0 → 1、restart 1/3、子を起動
    st->restarts++;
    dprintf(2, "supervisor: restart %d/%d\n", st->restarts, cfg->max_restarts);
    start_child(cfg, st);
  }
}

int main(int argc, char **argv) {
  struct config cfg;
  if (parse_options(argc, argv, &cfg) != 0) return 2;

  // -s: 自分を subreaper にする。自分の子孫で、親が先に終わったプロセス（孤児）は、ふつうは PID 1 の子になるが、
  // 一番近い subreaper の子になる【仕様（prctl(2) の PR_SET_CHILD_SUBREAPER。Linux だけ）】。
  //   例: 子 sh（101）が孫 sleep（205）を残して終わる → 205 の親は 1 ではなく監視役（100）→ reap_children が回収
  if (cfg.subreaper && prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) != 0) {
    dprintf(2, "supervisor: prctl: %s\n", strerror(errno));
    return 1;
  }

  // ハンドラを付けてから子を起動する。先に子を起動すると、ハンドラを付ける前に子が終わった SIGCHLD を取りこぼす
  // （既定の動作は「無視」なので、何も起きない）。
  if (selfpipe_install() != 0) {
    dprintf(2, "supervisor: selfpipe: %s\n", strerror(errno));
    return 1;
  }

  struct state st = {0, 0, -1, 0, -1, 0};
  start_child(&cfg, &st);

  struct pollfd wait_for;
  wait_for.fd = selfpipe_read_fd();
  wait_for.events = POLLIN;

  while (!g_finished) {
    // 1. 一番近い予定まで、シグナル（pipe の 1 バイト）を待つ。例: 時刻 2 → 100 ms 待つつもりで眠る
    int ready = poll(&wait_for, 1, next_timeout_ms(&st));
    // poll はシグナルで起こされると −1・EINTR を返す（SA_RESTART でもやり直されない）。pipe にはバイトが
    // 入っているので、次の poll がすぐに返る。ほかの失敗は直しようがないので終わる。
    if (ready < 0 && errno != EINTR) {
      dprintf(2, "supervisor: poll: %s\n", strerror(errno));
      return 1;
    }

    // 2. 届いたシグナルを全部読む。例: pipe [ 0x11 ] → SIGCHLD → 回収
    int signo;
    while ((signo = selfpipe_next_signal()) != 0) {
      if (signo == SIGCHLD)
        reap_children(&cfg, &st);
      else if (signo == SIGTERM || signo == SIGINT)
        begin_stop(&cfg, &st);
    }

    // 3. 時刻の来た予定を実行する。例: 時刻 102 → 再起動
    if (!g_finished) run_due_timers(&cfg, &st);
  }
  return g_exit_code;
}
