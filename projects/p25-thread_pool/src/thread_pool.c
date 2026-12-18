// 読む順番 2/2
//   前に読む: include/thread_pool.h
//   次に読む: なし（tests/test_pool.c で動きを確かめる）
//   このファイルが使う: pthread_mutex・pthread_cond・pthread_create・pthread_join（POSIX スレッド）、malloc
//   このファイルを使う: tests/test_pool.c、examples/
//
// スレッドプールの中身。列は輪の形の配列で、1 つの mutex と 2 つの条件変数で守る。
//
//   tasks（capacity 4、head 1、count 2 の例）
//   [0] 空   [1] 仕事 A   [2] 仕事 B   [3] 空
//            ↑ head（次に取り出す）        ↑ (head + count) % capacity（次に入れる）
//
//   値                    守る mutex   待つ人と、起こす人
//   tasks・head・count    lock         ワーカー: 空なら not_empty で待つ。投入する人が入れたら signal
//   state                 lock         投入する人: 満杯なら not_full で待つ。ワーカーが取り出したら signal
//                                      止めるとき: 両方を broadcast（待っている全員に、止まったことを知らせる）
//
// 条件変数（pthread_cond）: 「条件が成り立つまで眠る」ための道具。wait は、mutex を放して眠り、起きたら mutex を
// 取り直して戻る。この 2 つ（放す・眠る）が不可分なので、「条件を見た → 眠る」の間に起こされて取りこぼすことがない
// （p23 の self-pipe が防いだのと同じ競合）。
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdlib.h>

#include "thread_pool.h"

enum pool_state { RUNNING, DRAINING, STOPPING };

struct task {
  void (*fn)(void *);
  void *arg;
};

struct pool {
  pthread_mutex_t lock;
  pthread_cond_t not_empty;  // 列に仕事が入った、または止めた
  pthread_cond_t not_full;   // 列に空きができた、または止めた
  struct task *tasks;
  int capacity;
  int head;
  int count;
  enum pool_state state;
  pthread_t *workers;
  int worker_count;
  int joined;  // 1 なら、もうワーカーを join した（2 回 join しない）
};

static void *worker_main(void *arg) {
  // ワーカー 1 つ: 列から仕事を取り出して実行する、を止められるまで繰り返す。
  //
  // 例: 列 [A B]、state RUNNING
  //   回 | 列（取り出す前） | する事
  //   1  | [A B]          | A を取り出す → not_full を signal → mutex を放してから A を実行
  //   2  | [B]            | B を取り出して実行
  //   3  | []             | not_empty で眠る（mutex は放す）
  //   止められて起こされる: state DRAINING・列が空 → 終わる
  struct pool *pool = arg;
  for (;;) {
    pthread_mutex_lock(&pool->lock);
    // while で囲む（if ではない）: 起こされても、条件が成り立っているとは限らない。
    //   1. 別のワーカーが先に仕事を取ってしまった（1 つの仕事に 2 人が起こされることがある）
    //   2. 理由なく起きることがある（spurious wakeup）【仕様（pthread_cond_wait(3) の「Spurious Wakeups」）】
    // 起きるたびに、条件をもう一度見る。
    while (pool->count == 0 && pool->state == RUNNING) pthread_cond_wait(&pool->not_empty, &pool->lock);
    // STOPPING: 列に残っていても取らずに終わる（shutdown_now は、もう列を空にしてある）。
    // DRAINING: 列が空になってから終わる（それまでは下で取り出して実行する）。
    if (pool->state == STOPPING || (pool->state == DRAINING && pool->count == 0)) {
      pthread_mutex_unlock(&pool->lock);
      return NULL;
    }
    // 先頭から 1 つ取り出す。例: head 1、count 2 → 仕事 A、head 2、count 1
    struct task task = pool->tasks[pool->head];
    pool->head = (pool->head + 1) % pool->capacity;
    pool->count--;
    // 空きができたので、満杯で待っている投入する人を 1 人起こす。
    pthread_cond_signal(&pool->not_full);
    pthread_mutex_unlock(&pool->lock);
    // 仕事は mutex を放してから実行する。持ったまま実行すると、その間ほかのワーカーも投入する人も列に触れず、
    // スレッドが何個あっても、1 つずつしか進まない。
    task.fn(task.arg);
  }
}

struct pool *pool_create(int threads, int capacity) {
  // 例: pool_create(4, 16) → 空の列（16 個ぶん）、RUNNING、ワーカー 4 つが not_empty で眠る
  if (threads < 1 || capacity < 1) return NULL;
  struct pool *pool = calloc(1, sizeof *pool);
  if (pool == NULL) return NULL;
  pool->tasks = calloc((size_t)capacity, sizeof *pool->tasks);
  pool->workers = calloc((size_t)threads, sizeof *pool->workers);
  if (pool->tasks == NULL || pool->workers == NULL) {
    free(pool->tasks);
    free(pool->workers);
    free(pool);
    return NULL;
  }
  pool->capacity = capacity;
  pool->state = RUNNING;
  pthread_mutex_init(&pool->lock, NULL);
  pthread_cond_init(&pool->not_empty, NULL);
  pthread_cond_init(&pool->not_full, NULL);
  for (int i = 0; i < threads; i++) {
    if (pthread_create(&pool->workers[i], NULL, worker_main, pool) != 0) {
      // 途中で作れなくなった: 作った分を止めてから失敗を返す
      pool->worker_count = i;
      pool_shutdown_now(pool);
      pool_destroy(pool);
      return NULL;
    }
  }
  pool->worker_count = threads;
  return pool;
}

static int submit(struct pool *pool, void (*fn)(void *), void *arg, int wait_if_full) {
  // 列の後ろに入れる。wait_if_full が 1 なら、満杯の間 not_full で待つ（背圧）。
  //
  // 例: capacity 2、列 [A B]（満杯）、C を入れる
  //   投入する人: count 2 = capacity → not_full で眠る
  //   ワーカーが A を取り出す → not_full を signal → 起きる → count 1 < 2 → (head + 1) % 2 の位置に C → not_empty を signal
  pthread_mutex_lock(&pool->lock);
  while (pool->count == pool->capacity && pool->state == RUNNING) {
    if (!wait_if_full) {
      pthread_mutex_unlock(&pool->lock);
      return 1;
    }
    pthread_cond_wait(&pool->not_full, &pool->lock);
  }
  // 待っている間に止められたかもしれないので、入れる直前に見る。
  if (pool->state != RUNNING) {
    pthread_mutex_unlock(&pool->lock);
    return -1;
  }
  int tail = (pool->head + pool->count) % pool->capacity;
  pool->tasks[tail].fn = fn;
  pool->tasks[tail].arg = arg;
  pool->count++;
  // 眠っているワーカーを 1 人起こす（全員を起こすと、1 人以外は条件を見て、また眠るだけ）。
  pthread_cond_signal(&pool->not_empty);
  pthread_mutex_unlock(&pool->lock);
  return 0;
}

int pool_submit(struct pool *pool, void (*fn)(void *), void *arg) {
  return submit(pool, fn, arg, 1);
}

int pool_try_submit(struct pool *pool, void (*fn)(void *), void *arg) {
  return submit(pool, fn, arg, 0);
}

static void join_workers(struct pool *pool) {
  // 全部のワーカーの終わりを待つ。2 回目以降は何もしない（shutdown の後に destroy が呼ばれる）。
  // joined を mutex の外で読み書きするのは、join を呼ぶのはプールを持つ 1 つのスレッドだけ、という約束のため
  // （複数のスレッドから shutdown を同時に呼ぶことは、仕様で扱わない【簡略化】）。
  if (pool->joined) return;
  for (int i = 0; i < pool->worker_count; i++) pthread_join(pool->workers[i], NULL);
  pool->joined = 1;
}

void pool_shutdown(struct pool *pool) {
  // 例: 列 [A B C]、ワーカー 1 つ → DRAINING にする → ワーカーは A・B・C を実行してから終わる → join
  pthread_mutex_lock(&pool->lock);
  if (pool->state == RUNNING) pool->state = DRAINING;
  // 眠っている全員（ワーカーと、満杯で待つ投入する人）を起こし、state を見直させる。
  // signal（1 人だけ）では足りない: 眠っている全員が、止まったことを知る必要がある。
  pthread_cond_broadcast(&pool->not_empty);
  pthread_cond_broadcast(&pool->not_full);
  pthread_mutex_unlock(&pool->lock);
  join_workers(pool);
}

size_t pool_shutdown_now(struct pool *pool) {
  // 例: 列 [B C D]、ワーカーが A を実行中 → STOPPING、列を空にして 3 を返す。A の終わりを待って join
  pthread_mutex_lock(&pool->lock);
  pool->state = STOPPING;
  size_t discarded = (size_t)pool->count;
  pool->count = 0;
  pthread_cond_broadcast(&pool->not_empty);
  pthread_cond_broadcast(&pool->not_full);
  pthread_mutex_unlock(&pool->lock);
  join_workers(pool);
  return discarded;
}

void pool_destroy(struct pool *pool) {
  if (pool == NULL) return;
  pool_shutdown(pool);
  pthread_cond_destroy(&pool->not_empty);
  pthread_cond_destroy(&pool->not_full);
  pthread_mutex_destroy(&pool->lock);
  free(pool->tasks);
  free(pool->workers);
  free(pool);
}
