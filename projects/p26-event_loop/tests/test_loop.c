// p26-event_loop の単体テスト。include/event_loop.h の約束を、pipe とタイマーで確かめる。
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "event_loop.h"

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

// ===== タイマー =====
static int g_order[8], g_order_count;
static int64_t g_fired_at[8];
static int64_t g_start;
static void record(struct loop *loop, void *arg) {
  (void)loop;
  int id = (int)(long)arg;
  g_fired_at[id] = loop_now() - g_start;
  g_order[g_order_count++] = id;
}
static void stop_now(struct loop *loop, void *arg) {
  (void)arg;
  loop_stop(loop);
}
static int g_forever_count;
static void rearm_forever(struct loop *loop, void *arg) {
  // 止められるまで、delay 0 で自分を足し続ける
  (void)arg;
  g_forever_count++;
  loop_add_timer(loop, 0, rearm_forever, NULL);
}
static int g_rearm_count;
static void rearm(struct loop *loop, void *arg) {
  (void)arg;
  if (++g_rearm_count < 5) loop_add_timer(loop, 0, rearm, NULL);
}

// ===== fd =====
static int g_reads, g_writes;
static char g_got[64];
static void on_pipe_read(struct loop *loop, int fd, unsigned events, void *arg) {
  (void)arg;
  if (events & LOOP_READ) {
    ssize_t n = read(fd, g_got, sizeof g_got - 1);
    if (n > 0) g_got[n] = '\0';
    g_reads++;
    loop_unwatch(loop, fd);
  }
}
static void on_pipe_write(struct loop *loop, int fd, unsigned events, void *arg) {
  (void)arg;
  if (events & LOOP_WRITE) {
    g_writes++;
    if (write(fd, "hello", 5) != 5) g_writes = -100;
    loop_unwatch(loop, fd);
  }
}
static int g_level_calls;
static void read_one_byte(struct loop *loop, int fd, unsigned events, void *arg) {
  // 1 バイトだけ読む。レベルトリガなので、残りがある間は、次の周でまた呼ばれる
  (void)events;
  (void)arg;
  char c;
  if (read(fd, &c, 1) == 1) g_level_calls++;
  if (g_level_calls == 5) loop_unwatch(loop, fd);
}
static int g_paused_calls;
static void count_paused(struct loop *loop, int fd, unsigned events, void *arg) {
  (void)loop;
  (void)fd;
  (void)events;
  (void)arg;
  g_paused_calls++;
}

int main(void) {
  // 1. タイマーは時刻の順に、だいたい時刻どおりに呼ばれる（30・10・20 ms の順に足す）
  {
    struct loop *loop = loop_create();
    g_order_count = 0;
    g_start = loop_now();
    loop_add_timer(loop, 30, record, (void *)3);
    loop_add_timer(loop, 10, record, (void *)1);
    loop_add_timer(loop, 20, record, (void *)2);
    loop_run(loop);
    int in_order = g_order_count == 3 && g_order[0] == 1 && g_order[1] == 2 && g_order[2] == 3;
    int on_time = 1;
    for (int i = 1; i <= 3; i++)
      if (g_fired_at[i] < i * 10 || g_fired_at[i] > i * 10 + 20) on_time = 0;
    CHECK("タイマーは早い順に、時刻から 0〜20 ms 以内に呼ばれる", in_order && on_time);
    printf("       （10・20・30 ms のタイマーが、%lld・%lld・%lld ms に呼ばれた）\n", (long long)g_fired_at[1],
           (long long)g_fired_at[2], (long long)g_fired_at[3]);
    loop_destroy(loop);
  }

  // 2. 同じ時刻のタイマーは、足した順に呼ばれる
  {
    struct loop *loop = loop_create();
    g_order_count = 0;
    for (long i = 1; i <= 5; i++) loop_add_timer(loop, 5, record, (void *)i);
    loop_run(loop);
    CHECK("同じ時刻のタイマーは足した順", g_order_count == 5 && g_order[0] == 1 && g_order[4] == 5);
    loop_destroy(loop);
  }

  // 3. 取り消したタイマーは呼ばれない。もう一度の取り消しは −1
  {
    struct loop *loop = loop_create();
    g_order_count = 0;
    long a = loop_add_timer(loop, 10, record, (void *)1);
    loop_add_timer(loop, 20, record, (void *)2);
    int first = loop_cancel_timer(loop, a);
    int second = loop_cancel_timer(loop, a);
    loop_run(loop);
    CHECK("取り消したタイマーは呼ばれない", first == 0 && second == -1 && g_order_count == 1 && g_order[0] == 2);
    loop_destroy(loop);
  }

  // 4. タイマーの中で delay 0 のタイマーを足し直しても、ループは進む（同じ周で回り続けない）
  {
    struct loop *loop = loop_create();
    g_rearm_count = 0;
    loop_add_timer(loop, 0, rearm, NULL);
    loop_run(loop);
    CHECK("delay 0 のタイマーを足し直しても止まらず、5 回で終わる", g_rearm_count == 5);
    loop_destroy(loop);
  }

  // 5. pipe: 書けると知らされて書き、読めると知らされて読む
  {
    struct loop *loop = loop_create();
    int fds[2];
    if (pipe2(fds, O_NONBLOCK) != 0) return 1;
    g_reads = g_writes = 0;
    g_got[0] = '\0';
    loop_watch(loop, fds[0], LOOP_READ, on_pipe_read, NULL);
    loop_watch(loop, fds[1], LOOP_WRITE, on_pipe_write, NULL);
    loop_run(loop);  // 両方が unwatch したら、見張るものがなくなって戻る
    CHECK("pipe: 書ける → 書く → 読める → 読む", g_writes == 1 && g_reads == 1 && strcmp(g_got, "hello") == 0);
    close(fds[0]);
    close(fds[1]);
    loop_destroy(loop);
  }

  // 6. レベルトリガ: 5 バイトを 1 バイトずつ読むと、5 回呼ばれる（読み残しがある限り、知らされ続ける）
  {
    struct loop *loop = loop_create();
    int fds[2];
    if (pipe2(fds, O_NONBLOCK) != 0) return 1;
    if (write(fds[1], "abcde", 5) != 5) return 1;
    g_level_calls = 0;
    loop_watch(loop, fds[0], LOOP_READ, read_one_byte, NULL);
    loop_add_timer(loop, 500, stop_now, NULL);  // 念のための上限
    loop_run(loop);
    CHECK("レベルトリガ: 読み残しがあれば、次の周でまた呼ばれる（5 回）", g_level_calls == 5);
    close(fds[0]);
    close(fds[1]);
    loop_destroy(loop);
  }

  // 7. events 0 で止めた fd は、データがあっても、相手が閉じても呼ばれない
  {
    struct loop *loop = loop_create();
    int fds[2];
    if (pipe2(fds, O_NONBLOCK) != 0) return 1;
    if (write(fds[1], "x", 1) != 1) return 1;
    close(fds[1]);  // 相手が閉じた（EPOLLHUP）
    g_paused_calls = 0;
    loop_watch(loop, fds[0], LOOP_READ, count_paused, NULL);
    loop_watch(loop, fds[0], 0, count_paused, NULL);
    loop_add_timer(loop, 50, stop_now, NULL);
    loop_run(loop);
    CHECK("events 0 の fd は、HUP でも呼ばれない", g_paused_calls == 0);
    loop_unwatch(loop, fds[0]);
    close(fds[0]);
    loop_destroy(loop);
  }

  // 8. loop_stop: タイマーの中から止める（後のタイマーは呼ばれない）
  {
    struct loop *loop = loop_create();
    g_order_count = 0;
    loop_add_timer(loop, 10, stop_now, NULL);
    loop_add_timer(loop, 200, record, (void *)1);
    loop_run(loop);
    CHECK("loop_stop で止まり、後のタイマーは呼ばれない", g_order_count == 0);
    loop_destroy(loop);
  }

  // 8b. タイマーが delay 0 で自分を足し続けていても、fd の知らせは届く（タイマーが周を独り占めしない）
  {
    struct loop *loop = loop_create();
    int fds[2];
    if (pipe2(fds, O_NONBLOCK) != 0) return 1;
    if (write(fds[1], "hello", 5) != 5) return 1;
    g_reads = 0;
    g_forever_count = 0;
    loop_watch(loop, fds[0], LOOP_READ, on_pipe_read, NULL);
    loop_add_timer(loop, 0, rearm_forever, NULL);
    loop_add_timer(loop, 100, stop_now, NULL);
    loop_run(loop);
    CHECK("足し続けるタイマーがあっても、fd の知らせが届く", g_reads == 1 && g_forever_count > 0);
    close(fds[0]);
    close(fds[1]);
    loop_destroy(loop);
  }

  // 9. 見張っていない fd の unwatch は −1
  {
    struct loop *loop = loop_create();
    CHECK("見張っていない fd の unwatch は −1", loop_unwatch(loop, 3) == -1 && loop_unwatch(loop, 100000) == -1);
    loop_destroy(loop);
  }

  printf("test_loop: %d/%d cases passed\n", g_pass, g_pass + g_fail);
  return g_fail == 0 ? 0 : 1;
}
