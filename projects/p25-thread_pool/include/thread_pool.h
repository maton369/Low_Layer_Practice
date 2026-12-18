// 読む順番 1/2（全体の順番と前提は docs/pool_basics.md の「読む順番」）
//   前に読む: docs/pool_basics.md
//   次に読む: src/thread_pool.c
//   このファイルが使う: なし
//   このファイルを使う: src/thread_pool.c、tests/test_pool.c、examples/
//
// スレッドプールの約束（この課題の仕様。変更しない）。
//
//   投入する人 ──pool_submit──> [ 列（上限 capacity）] ──> ワーカーのスレッド（threads 個）が取り出して実行
//                               満杯なら、投入する人が待つ（背圧）
//
// 状態の移り変わり:
//
//   RUNNING ──pool_shutdown────> DRAINING（新しい投入を断る。列に残った仕事は全部実行する）─┐
//      │                                                                               ├─> 全部のワーカーが終わる
//      └─────pool_shutdown_now─> STOPPING（新しい投入を断る。列に残った仕事は捨てる）────┘
#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <stddef.h>

struct pool;

// threads 個のワーカーと、上限 capacity の列を持つプールを作る。失敗（引数が 1 未満・メモリ・スレッドを作れない）で NULL。
struct pool *pool_create(int threads, int capacity);

// 仕事 fn(arg) を列に入れる。列が満杯なら、空くまで待つ。
// 成功で 0。プールが止められている（または待っている間に止められた）なら −1（仕事は実行されない）。
// fn は、いずれかのワーカーのスレッドで、ちょうど 1 回実行される。
int pool_submit(struct pool *pool, void (*fn)(void *), void *arg);

// pool_submit と同じだが、列が満杯なら待たずに 1 を返す（入れない）。止められていれば −1。
int pool_try_submit(struct pool *pool, void (*fn)(void *), void *arg);

// 新しい投入を断り、列に残った仕事を全部実行してから、全部のワーカーの終わりを待つ。
void pool_shutdown(struct pool *pool);

// 新しい投入を断り、列に残った（まだ始まっていない）仕事を捨て、実行中の仕事の終わりを待つ。捨てた数を返す。
size_t pool_shutdown_now(struct pool *pool);

// 止められていなければ pool_shutdown をしてから、メモリを返す。
void pool_destroy(struct pool *pool);

#endif
