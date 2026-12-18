// 読む順番 1/5（全体の順番と前提は docs/supervisor_basics.md の「読む順番」）
//   前に読む: docs/supervisor_basics.md
//   次に読む: src/options.c
//   このファイルが使う: なし
//   このファイルを使う: src/options.c、src/selfpipe.c、src/child.c、src/main.c
//
// 監視役の設定（引数から決まり、起動後は変わらない）と、監視の状態（メインのループが書き換える）の型。
// 設定と状態を分けておくと、「どこで何が変わるか」が main.c のループだけに集まる。
#ifndef SUPERVISOR_H
#define SUPERVISOR_H

#include <stdint.h>
#include <sys/types.h>

// 再起動の方針（-r）。systemd の Restart=no・on-failure・always と同じ意味。
enum restart_policy { RESTART_NO, RESTART_ON_FAILURE, RESTART_ALWAYS };

// 引数から決まる設定。
//   例: supervisor -r on-failure -n 3 -d 100 -t 2000 -f 16 -s -- ./fail 3
//     policy        RESTART_ON_FAILURE
//     max_restarts  3
//     delay_ms      100
//     stop_ms       2000
//     nofile        16（-f がなければ −1 = 変えない）
//     subreaper     1
//     argv          → { "./fail", "3", NULL }（main の argv の途中を指す。写さない）
struct config {
  enum restart_policy policy;
  int max_restarts;
  long delay_ms;
  long stop_ms;
  long nofile;
  int subreaper;
  char **argv;
};

// メインのループが持つ監視の状態。
//   child_pid       動いている子の PID。いなければ 0
//   restarts        これまでに再起動した回数
//   restart_at_ms   次に起動する時刻（単調な時計の ms）。予定がなければ −1
//   stopping        SIGTERM・SIGINT を受けて止めている途中なら 1（再起動しない）
//   kill_at_ms      SIGKILL を送る時刻。予定がなければ −1
//   last_status     最後の子の終わり方を、監視役の終了コードの形にしたもの（code ならその値、signal n なら 128 + n）
struct state {
  pid_t child_pid;
  int restarts;
  int64_t restart_at_ms;
  int stopping;
  int64_t kill_at_ms;
  int last_status;
};

// options.c: argv を読んで cfg を埋める。誤りなら使い方を標準エラーに書いて −1。
int parse_options(int argc, char **argv, struct config *cfg);

// selfpipe.c: シグナルを pipe の 1 バイトに変える仕組み。
int selfpipe_install(void);
int selfpipe_read_fd(void);
int selfpipe_next_signal(void);

// child.c: 子の起動と、終わり方の変換。
pid_t spawn_child(const struct config *cfg);
int status_to_exit_code(int wait_status);

// main.c と child.c が使う、単調な時計（巻き戻らない）の今の時刻（ms）。
int64_t now_ms(void);

#endif
