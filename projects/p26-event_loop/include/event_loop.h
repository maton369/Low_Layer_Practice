// 読む順番 1/3（全体の順番と前提は docs/loop_basics.md の「読む順番」）
//   前に読む: docs/loop_basics.md
//   次に読む: src/event_loop.c
//   このファイルが使う: なし
//   このファイルを使う: src/event_loop.c、src/echo_server.c、tests/test_loop.c
//
// イベントループの約束（この課題の仕様。変更しない）。1 つのスレッドで、多数の fd とタイマーを扱う。
//
//   loop_run の 1 周:
//     1. 一番近いタイマーまでの時間を、epoll_wait の待ち時間にする
//     2. epoll_wait で、読める・書ける fd を待つ（カーネルの中で眠る）
//     3. 準備のできた fd のコールバックを呼ぶ
//     4. 時刻の来たタイマーのコールバックを呼ぶ
//   コールバックの中で眠ってはいけない（その間、ほかの全部の fd とタイマーが止まる）。
#ifndef EVENT_LOOP_H
#define EVENT_LOOP_H

#include <stdint.h>

#define LOOP_READ 1u   // 読める（データが来た、相手が閉じた、listen の fd に接続が来た）
#define LOOP_WRITE 2u  // 書ける（送信のバッファに空きがある）

struct loop;
typedef void (*loop_io_cb)(struct loop *loop, int fd, unsigned events, void *arg);
typedef void (*loop_timer_cb)(struct loop *loop, void *arg);

// 作る。失敗で NULL。
struct loop *loop_create(void);

// fd を events（LOOP_READ・LOOP_WRITE の組み合わせ）で見張り、準備ができたら cb(loop, fd, 起きた events, arg) を呼ぶ。
// 同じ fd をもう一度渡すと、events・cb・arg を置き換える。events が 0 なら、見張りを一時的に止める（登録は残る）。
// 成功で 0、失敗で −1。
int loop_watch(struct loop *loop, int fd, unsigned events, loop_io_cb cb, void *arg);

// fd の見張りをやめる（fd は閉じない）。コールバックの中から呼んでもよい。成功で 0、見張っていなければ −1。
int loop_unwatch(struct loop *loop, int fd);

// delay_ms 後に 1 回だけ cb(loop, arg) を呼ぶ。取り消し用の番号（1 以上）を返す。失敗で −1。
long loop_add_timer(struct loop *loop, int64_t delay_ms, loop_timer_cb cb, void *arg);

// タイマーを取り消す。まだ呼ばれていなければ 0、もう呼ばれた・知らない番号なら −1。
int loop_cancel_timer(struct loop *loop, long id);

// ループを回す。loop_stop が呼ばれるか、見張る fd もタイマーもなくなったら 0 を返す。epoll の失敗で −1。
int loop_run(struct loop *loop);

// loop_run を、今の 1 周が終わったところで止める（コールバックの中から呼ぶ）。
void loop_stop(struct loop *loop);

// 単調な時計の今の時刻（ms）。
int64_t loop_now(void);

// メモリを返す。見張っている fd は閉じない。
void loop_destroy(struct loop *loop);

#endif
