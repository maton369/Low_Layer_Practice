// p25-thread_pool のテスト。include/thread_pool.h の約束を、1 つずつ確かめる。
// ASan・UBSan 付きと、TSan（データ競合の検出）付きの 2 回ビルドして動かす（Makefile）。
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "thread_pool.h"

static int g_pass, g_fail;
#define CHECK(name, cond)                                   \
  do {                                                      \
    if (cond) {                                             \
      g_pass++;                                             \
      printf("  OK   %s\n", name);                          \
    } else {                                                \
      g_fail++;                                             \
      printf("  FAIL %s（%s:%d）\n", name, __FILE__, __LINE__); \
    }                                                       \
  } while (0)

static void sleep_ms(long ms) {
  struct timespec ts = {ms / 1000, (ms % 1000) * 1000000};
  nanosleep(&ts, NULL);
}

static int count_threads(void) {
  // このプロセスのスレッドの数（/proc/self/task の中の数）
  DIR *dir = opendir("/proc/self/task");
  int n = 0;
  struct dirent *e;
  while (dir != NULL && (e = readdir(dir)) != NULL)
    if (e->d_name[0] != '.') n++;
  if (dir != NULL) closedir(dir);
  return n;
}

// ===== 仕事の例 =====

static atomic_long g_sum;
static void add_value(void *arg) { atomic_fetch_add(&g_sum, (long)(size_t)arg); }

static atomic_int g_ran[10000];
static void mark(void *arg) { atomic_fetch_add(&g_ran[(size_t)arg], 1); }

// 門: open されるまで、仕事を止めておく（満杯の状態や、実行中の仕事を作るため）
static pthread_mutex_t g_gate_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_gate_cond = PTHREAD_COND_INITIALIZER;
static int g_gate_open;
static atomic_int g_started, g_finished;
static void gate_reset(void) {
  pthread_mutex_lock(&g_gate_lock);
  g_gate_open = 0;
  pthread_mutex_unlock(&g_gate_lock);
  atomic_store(&g_started, 0);
  atomic_store(&g_finished, 0);
}
static void gate_open(void) {
  pthread_mutex_lock(&g_gate_lock);
  g_gate_open = 1;
  pthread_cond_broadcast(&g_gate_cond);
  pthread_mutex_unlock(&g_gate_lock);
}
static void wait_gate(void *arg) {
  (void)arg;
  atomic_fetch_add(&g_started, 1);
  pthread_mutex_lock(&g_gate_lock);
  while (!g_gate_open) pthread_cond_wait(&g_gate_cond, &g_gate_lock);
  pthread_mutex_unlock(&g_gate_lock);
  atomic_fetch_add(&g_finished, 1);
}
static void *open_later(void *arg) {
  // 50 ms 待ってから門を開ける。shutdown_now が先に「止める・捨てる」を済ませてから、実行中の仕事を終わらせるため
  // （すぐ開けると、ワーカーが次の仕事を取ってしまい、捨てる数が変わる）。
  (void)arg;
  sleep_ms(50);
  gate_open();
  return NULL;
}
static void wait_started(int n) {
  for (int i = 0; i < 2000 && atomic_load(&g_started) < n; i++) sleep_ms(1);
}

// 4 つのスレッドから try_submit を同時に呼び続ける（ワーカーが列を書き換えているのと同時に、列を見る）。
// TSan は、実際に同時に触ったときだけ競合を報告するので、同時に触る機会をたくさん作る。
static atomic_long g_accepted, g_executed;
static void count_executed(void *arg) {
  (void)arg;
  atomic_fetch_add(&g_executed, 1);
}
static void *try_many(void *arg) {
  struct pool *pool = arg;
  for (int i = 0; i < 50000; i++)
    if (pool_try_submit(pool, count_executed, NULL) == 0) atomic_fetch_add(&g_accepted, 1);
  return NULL;
}

// 別のスレッドから、仕事を n 個投入する（満杯で止まるかを、外から見るため）
struct submitter {
  struct pool *pool;
  int n;
  atomic_int done;      // 投入できた数
  atomic_int last_rc;   // 最後の pool_submit の戻り値
};
static void *submit_many(void *arg) {
  struct submitter *s = arg;
  for (int i = 0; i < s->n; i++) {
    int rc = pool_submit(s->pool, wait_gate, NULL);
    atomic_store(&s->last_rc, rc);
    if (rc != 0) break;
    atomic_fetch_add(&s->done, 1);
  }
  return NULL;
}

int main(void) {
  // スレッドの数の基準は、1 つプールを作って片付けた後に数える。TSan は、最初にスレッドを作ったときに、自分の
  // 後ろで働くスレッドを起動するので、その前に数えると、最後に 1 つ多く見える【観測（clang の TSan で 10 が失敗した）】。
  pool_destroy(pool_create(1, 1));
  int threads_before = count_threads();

  // 1. 合計: 4 つのワーカー、列 16、10 万個の仕事。結果の合計が 1 + 2 + … + 100000 になる
  {
    atomic_store(&g_sum, 0);
    struct pool *pool = pool_create(4, 16);
    int ok = pool != NULL;
    for (long i = 1; ok && i <= 100000; i++) ok = pool_submit(pool, add_value, (void *)(size_t)i) == 0;
    if (pool != NULL) pool_shutdown(pool);
    CHECK("10 万個の仕事の合計", ok && atomic_load(&g_sum) == 100000L * 100001 / 2);
    pool_destroy(pool);
  }

  // 2. どの仕事も、ちょうど 1 回ずつ実行される（2 回実行も、取りこぼしもない）
  {
    for (int i = 0; i < 10000; i++) atomic_store(&g_ran[i], 0);
    struct pool *pool = pool_create(8, 4);
    for (size_t i = 0; pool != NULL && i < 10000; i++) pool_submit(pool, mark, (void *)i);
    pool_destroy(pool);
    int exactly_once = pool != NULL;
    for (int i = 0; i < 10000; i++)
      if (atomic_load(&g_ran[i]) != 1) exactly_once = 0;
    CHECK("1 万個の仕事が、ちょうど 1 回ずつ", exactly_once);
  }

  // 3. 背圧: ワーカー 1・列 2。1 つ目が実行中で止まり、2 つが列に入ると満杯。4 つ目の投入は待たされる
  {
    gate_reset();
    struct pool *pool = pool_create(1, 2);
    struct submitter s = {pool, 5, 0, 0};
    pthread_t t;
    if (pool != NULL) pthread_create(&t, NULL, submit_many, &s);
    wait_started(1);
    sleep_ms(200);
    int blocked = atomic_load(&s.done);  // 実行中 1 + 列 2 = 3 で止まっているはず
    gate_open();
    if (pool != NULL) pthread_join(t, NULL);
    pool_destroy(pool);
    CHECK("列が満杯なら、投入する人が待つ（3 つで止まり、門を開けると 5 つ全部）", pool != NULL && blocked == 3 &&
                                                                         atomic_load(&s.done) == 5 &&
                                                                         atomic_load(&g_finished) == 5);
  }

  // 4. try_submit: 満杯なら待たずに 1
  {
    gate_reset();
    struct pool *pool = pool_create(1, 1);
    int r1 = pool ? pool_try_submit(pool, wait_gate, NULL) : -9;  // 実行中になる
    wait_started(1);
    int r2 = pool ? pool_try_submit(pool, wait_gate, NULL) : -9;  // 列に入る
    int r3 = pool ? pool_try_submit(pool, wait_gate, NULL) : -9;  // 満杯
    gate_open();
    pool_destroy(pool);
    CHECK("try_submit は満杯なら 1 を返す", r1 == 0 && r2 == 0 && r3 == 1);
  }

  // 4b. try_submit を 4 つのスレッドから同時に 5 万回ずつ: 受け付けた数と、実行された数が同じ
  {
    atomic_store(&g_accepted, 0);
    atomic_store(&g_executed, 0);
    struct pool *pool = pool_create(4, 8);
    pthread_t t[4];
    for (int i = 0; pool != NULL && i < 4; i++) pthread_create(&t[i], NULL, try_many, pool);
    for (int i = 0; pool != NULL && i < 4; i++) pthread_join(t[i], NULL);
    pool_destroy(pool);
    CHECK("try_submit を 4 スレッドから同時に: 受け付けた数 = 実行された数",
          pool != NULL && atomic_load(&g_accepted) > 0 && atomic_load(&g_accepted) == atomic_load(&g_executed));
  }

  // 5. shutdown: 列に残った仕事を全部実行してから終わる
  {
    gate_reset();
    struct pool *pool = pool_create(1, 100);
    for (int i = 0; pool != NULL && i < 50; i++) pool_submit(pool, wait_gate, NULL);
    wait_started(1);
    gate_open();
    if (pool != NULL) pool_shutdown(pool);
    int finished = atomic_load(&g_finished);
    pool_destroy(pool);
    CHECK("shutdown は列の 50 個を全部実行する", pool != NULL && finished == 50);
  }

  // 6. shutdown_now: まだ始まっていない仕事を捨て、捨てた数を返す。実行中の 1 つは終わりまで待つ
  {
    gate_reset();
    struct pool *pool = pool_create(1, 100);
    for (int i = 0; pool != NULL && i < 11; i++) pool_submit(pool, wait_gate, NULL);
    wait_started(1);
    // 別のスレッドで少し後に門を開ける（shutdown_now は、実行中の仕事の終わりを待つため）
    pthread_t opener;
    pthread_create(&opener, NULL, open_later, NULL);
    size_t discarded = pool ? pool_shutdown_now(pool) : 0;
    pthread_join(opener, NULL);
    int finished = atomic_load(&g_finished);
    pool_destroy(pool);
    CHECK("shutdown_now は 10 個を捨て、実行中の 1 個だけが終わる", pool != NULL && discarded == 10 && finished == 1);
  }

  // 7. 止めた後の投入は −1
  {
    struct pool *pool = pool_create(2, 4);
    if (pool != NULL) pool_shutdown(pool);
    int rc = pool ? pool_submit(pool, add_value, NULL) : 0;
    int rc2 = pool ? pool_try_submit(pool, add_value, NULL) : 0;
    pool_destroy(pool);
    CHECK("止めた後の submit・try_submit は −1", rc == -1 && rc2 == -1);
  }

  // 8. 満杯で待っている投入する人は、shutdown_now で −1 になって戻る
  {
    gate_reset();
    struct pool *pool = pool_create(1, 1);
    struct submitter s = {pool, 10, 0, 0};
    pthread_t t;
    if (pool != NULL) pthread_create(&t, NULL, submit_many, &s);
    wait_started(1);
    sleep_ms(100);  // 実行中 1・列 1 で、3 つ目の投入が待っている
    pthread_t opener;
    pthread_create(&opener, NULL, open_later, NULL);
    if (pool != NULL) pool_shutdown_now(pool);
    if (pool != NULL) pthread_join(t, NULL);
    pthread_join(opener, NULL);
    pool_destroy(pool);
    CHECK("待っている投入する人は、止めると −1 で戻る", pool != NULL && atomic_load(&s.last_rc) == -1 && atomic_load(&s.done) == 2);
  }

  // 9. 引数の誤り
  CHECK("threads・capacity が 0 なら NULL", pool_create(0, 4) == NULL && pool_create(4, 0) == NULL);

  // 10. スレッドが残っていない
  sleep_ms(50);
  CHECK("全部の destroy の後、スレッドの数が元に戻る", count_threads() == threads_before);

  printf("p25-thread_pool: %d/%d cases passed\n", g_pass, g_pass + g_fail);
  return g_fail == 0 ? 0 : 1;
}
