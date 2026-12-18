// 読む順番 2/3
//   前に読む: include/event_loop.h
//   次に読む: src/echo_server.c
//   このファイルが使う: epoll（Linux）、clock_gettime、malloc
//   このファイルを使う: src/echo_server.c、tests/test_loop.c
//
// イベントループの中身。持つもの:
//
//   watchers[fd]   fd ごとの見張り（events・cb・arg・generation）。fd の番号をそのまま添字にする（fd は小さい整数）
//   heap           タイマーの最小ヒープ（when の小さい順。同じなら番号の小さい順）
//   epoll_fd       カーネルの見張りの表（epoll_create1 で作る。ここに fd を登録すると、カーネルが準備を見張る）
//
//   例: fd 5（接続）を読みで見張り、タイマーが 2 つ
//   watchers[5] = { events READ、cb on_client、generation 3 }    epoll の表: { 5: EPOLLIN、data = (3 << 32) | 5 }
//   heap = [ {when 1200, id 2}, {when 1500, id 1} ]
#define _GNU_SOURCE
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <time.h>
#include <unistd.h>

#include "event_loop.h"

struct watcher {
  int registered;     // loop_watch された（unwatch されていない）
  int in_epoll;       // 今 epoll の表に入っている（events が 0 なら外す）
  uint32_t kernel_events;  // 最後に epoll の表に書いた events（同じなら epoll_ctl を省く）
  unsigned events;
  loop_io_cb cb;
  void *arg;
  uint32_t generation;  // unwatch のたびに増やす。古い知らせを見分ける（下の dispatch_io）
};

struct timer {
  int64_t when;
  long id;
  int cancelled;
  loop_timer_cb cb;
  void *arg;
};

struct loop {
  int epoll_fd;
  struct watcher *watchers;
  int watcher_cap;
  int watch_count;      // registered の数
  struct timer **heap;
  int heap_count;
  int heap_cap;
  int live_timers;      // 取り消されていないタイマーの数
  long next_timer_id;
  int stopped;
};

int64_t loop_now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

struct loop *loop_create(void) {
  struct loop *loop = calloc(1, sizeof *loop);
  if (loop == NULL) return NULL;
  // EPOLL_CLOEXEC: exec した子に epoll の fd を渡さない（p23）
  loop->epoll_fd = epoll_create1(EPOLL_CLOEXEC);
  if (loop->epoll_fd < 0) {
    free(loop);
    return NULL;
  }
  loop->next_timer_id = 1;
  return loop;
}

// ===== fd の見張り =====

static int ensure_watcher(struct loop *loop, int fd) {
  // watchers[fd] まで使えるように広げる。例: cap 64、fd 100 → cap 128（2 倍ずつ）
  if (fd < loop->watcher_cap) return 0;
  int cap = loop->watcher_cap == 0 ? 64 : loop->watcher_cap;
  while (cap <= fd) cap *= 2;
  struct watcher *grown = realloc(loop->watchers, (size_t)cap * sizeof *grown);
  if (grown == NULL) return -1;
  memset(grown + loop->watcher_cap, 0, (size_t)(cap - loop->watcher_cap) * sizeof *grown);
  loop->watchers = grown;
  loop->watcher_cap = cap;
  return 0;
}

static int sync_epoll(struct loop *loop, int fd) {
  // watchers[fd] の events を、カーネルの epoll の表に写す。
  //   events 0 → 表から外す（EPOLL_CTL_DEL）。epoll は、頼まなくても相手が閉じた（EPOLLHUP）・エラー（EPOLLERR）を
  //   必ず知らせるので、表に残すと、止めたつもりの fd で何度も起こされ、CPU を回し続ける。
  //   events あり → 表になければ足す（ADD）、あれば変える（MOD）
  //
  // data.u64 に「世代 << 32 | fd」を入れておき、知らせが来たときに、今の見張りの知らせかを確かめる。
  struct watcher *w = &loop->watchers[fd];
  if (w->events == 0) {
    if (w->in_epoll && epoll_ctl(loop->epoll_fd, EPOLL_CTL_DEL, fd, NULL) != 0) return -1;
    w->in_epoll = 0;
    return 0;
  }
  struct epoll_event ev;
  memset(&ev, 0, sizeof ev);
  // レベルトリガ（既定）: 読み残しがある間は、epoll_wait のたびに知らせ続ける。エッジトリガ（EPOLLET）だと、
  // 状態が変わったときに 1 回だけ知らせるので、EAGAIN まで読み切らないと、残りが二度と知らされない（docs 3 節）。
  ev.events = ((w->events & LOOP_READ) ? EPOLLIN : 0) | ((w->events & LOOP_WRITE) ? EPOLLOUT : 0);
  // 表に入っていて、events も同じなら、カーネルに入らない。エコーサーバーは、コールバックのたびに見張りを決め直す
  // （loop_watch を呼ぶ）ので、省かないと往復 1 回ごとに epoll_ctl が 1〜2 回増える
  // 【観測（docs/loop_basics.md 5 節。往復 1 万回で epoll_ctl 15760 回 → 直した後の回数）】。
  if (w->in_epoll && w->kernel_events == ev.events) return 0;
  ev.data.u64 = ((uint64_t)w->generation << 32) | (uint32_t)fd;
  if (epoll_ctl(loop->epoll_fd, w->in_epoll ? EPOLL_CTL_MOD : EPOLL_CTL_ADD, fd, &ev) != 0) return -1;
  w->in_epoll = 1;
  w->kernel_events = ev.events;
  return 0;
}

int loop_watch(struct loop *loop, int fd, unsigned events, loop_io_cb cb, void *arg) {
  // 例: loop_watch(loop, 5, LOOP_READ, on_client, conn) → watchers[5] を埋め、epoll に fd 5 を EPOLLIN で ADD
  //     もう一度 loop_watch(loop, 5, LOOP_READ | LOOP_WRITE, …) → EPOLLIN | EPOLLOUT に MOD
  if (fd < 0 || ensure_watcher(loop, fd) != 0) return -1;
  struct watcher *w = &loop->watchers[fd];
  if (!w->registered) {
    w->registered = 1;
    loop->watch_count++;
  }
  w->events = events;
  w->cb = cb;
  w->arg = arg;
  if (sync_epoll(loop, fd) != 0) {
    w->registered = 0;
    loop->watch_count--;
    return -1;
  }
  return 0;
}

int loop_unwatch(struct loop *loop, int fd) {
  // 例: fd 5 を unwatch → epoll から DEL、generation 3 → 4、registered 0
  //     この周の epoll_wait がもう返した fd 5 の知らせ（世代 3）は、dispatch_io で捨てられる
  if (fd < 0 || fd >= loop->watcher_cap || !loop->watchers[fd].registered) return -1;
  struct watcher *w = &loop->watchers[fd];
  w->events = 0;
  sync_epoll(loop, fd);
  w->registered = 0;
  w->generation++;
  loop->watch_count--;
  return 0;
}

// ===== タイマー（最小ヒープ） =====

static int earlier(const struct timer *a, const struct timer *b) {
  // a が b より先か。同じ時刻なら、先に足した方（番号の小さい方）を先にする（足した順に呼ぶ）。
  return a->when < b->when || (a->when == b->when && a->id < b->id);
}

static void heap_swap(struct loop *loop, int i, int j) {
  struct timer *t = loop->heap[i];
  loop->heap[i] = loop->heap[j];
  loop->heap[j] = t;
}

static int heap_push(struct loop *loop, struct timer *t) {
  // 末尾に入れて、親より先なら上に上げる（01 の二分ヒープ）。
  //   例: heap = [1200, 1500]、1100 を入れる → [1200, 1500, 1100] → 親（0 番 1200）より先なので入れ替え → [1100, 1500, 1200]
  if (loop->heap_count == loop->heap_cap) {
    int cap = loop->heap_cap == 0 ? 16 : loop->heap_cap * 2;
    struct timer **grown = realloc(loop->heap, (size_t)cap * sizeof *grown);
    if (grown == NULL) return -1;
    loop->heap = grown;
    loop->heap_cap = cap;
  }
  int i = loop->heap_count++;
  loop->heap[i] = t;
  while (i > 0 && earlier(loop->heap[i], loop->heap[(i - 1) / 2])) {
    heap_swap(loop, i, (i - 1) / 2);
    i = (i - 1) / 2;
  }
  return 0;
}

static struct timer *heap_pop(struct loop *loop) {
  // 先頭（一番早い）を取り出し、末尾を先頭に移して、子より遅ければ下に下げる。
  //   例: [1100, 1500, 1200] → 1100 を返す。[1200, 1500] に整える
  struct timer *top = loop->heap[0];
  loop->heap[0] = loop->heap[--loop->heap_count];
  int i = 0;
  for (;;) {
    int left = 2 * i + 1, right = left + 1, smallest = i;
    if (left < loop->heap_count && earlier(loop->heap[left], loop->heap[smallest])) smallest = left;
    if (right < loop->heap_count && earlier(loop->heap[right], loop->heap[smallest])) smallest = right;
    if (smallest == i) break;
    heap_swap(loop, i, smallest);
    i = smallest;
  }
  return top;
}

long loop_add_timer(struct loop *loop, int64_t delay_ms, loop_timer_cb cb, void *arg) {
  // 例: 今 1000 ms、delay 200 → when 1200、id 2 をヒープに入れる
  struct timer *t = calloc(1, sizeof *t);
  if (t == NULL) return -1;
  t->when = loop_now() + (delay_ms > 0 ? delay_ms : 0);
  t->id = loop->next_timer_id++;
  t->cb = cb;
  t->arg = arg;
  if (heap_push(loop, t) != 0) {
    free(t);
    return -1;
  }
  loop->live_timers++;
  return t->id;
}

int loop_cancel_timer(struct loop *loop, long id) {
  // ヒープの中から番号で探し、印を付けるだけ（取り出さない）。印の付いたタイマーは、先頭に来たときに捨てる。
  // ヒープの途中から抜くには、各タイマーの位置を覚えておく必要がある。探すのは O(タイマーの数) だが、簡単にした【簡略化】。
  for (int i = 0; i < loop->heap_count; i++) {
    if (loop->heap[i]->id == id && !loop->heap[i]->cancelled) {
      loop->heap[i]->cancelled = 1;
      loop->live_timers--;
      return 0;
    }
  }
  return -1;
}

static int next_timeout(struct loop *loop) {
  // epoll_wait の待ち時間（ms）: 一番早いタイマーまで。タイマーがなければ −1（いつまでも待つ）。
  // 先頭の取り消されたタイマーは、ここで捨てる。
  //   例: 今 1000、先頭 when 1200 → 200
  while (loop->heap_count > 0 && loop->heap[0]->cancelled) free(heap_pop(loop));
  if (loop->heap_count == 0) return -1;
  int64_t wait = loop->heap[0]->when - loop_now();
  if (wait < 0) wait = 0;
  if (wait > 60000) wait = 60000;
  return (int)wait;
}

static void run_due_timers(struct loop *loop) {
  // 時刻の来たタイマーを、早い順に呼ぶ。コールバックの中で足されたタイマー（delay 0 でも）は、次の周に回す。
  // now を最初に 1 回だけ読むので、足し直されたタイマーは時計が 1 ms 進めば「まだ」になり、ここから抜けられる。
  // 番号（last_id）で区切るのは、同じ 1 ms の中で足し直し続けるタイマーが、その 1 ms のあいだ周を独り占めして、
  // fd の知らせを待たせるのを防ぐため【観測（区切りを外しても tests は通った。1 ms で抜けるため。docs 6 節）】。
  int64_t now = loop_now();
  long last_id = loop->next_timer_id;  // この周の時点の最大の番号。これ以上は次の周
  while (loop->heap_count > 0 && loop->heap[0]->when <= now && loop->heap[0]->id < last_id && !loop->stopped) {
    struct timer *t = heap_pop(loop);
    if (!t->cancelled) {
      loop->live_timers--;
      t->cb(loop, t->arg);
    }
    free(t);
  }
}

// ===== ループ =====

static void dispatch_io(struct loop *loop, const struct epoll_event *ev) {
  // epoll の知らせ 1 つを、見張りのコールバックに渡す。
  // 古い知らせは捨てる: 同じ周の前のコールバックが、この fd を unwatch して閉じ、さらに accept が同じ番号を
  // 別の接続に使い直していることがある。その知らせを新しい接続に渡すと、相手を取り違える。
  //   例: 知らせ data = (3 << 32) | 5、watchers[5].generation が 4（unwatch された）→ 捨てる
  int fd = (int)(uint32_t)ev->data.u64;
  uint32_t generation = (uint32_t)(ev->data.u64 >> 32);
  if (fd >= loop->watcher_cap) return;
  struct watcher *w = &loop->watchers[fd];
  if (!w->registered || w->generation != generation || w->events == 0) return;
  unsigned events = 0;
  // EPOLLHUP（相手が閉じた）・EPOLLERR は、読みの知らせとして渡す。read が 0 か −1 を返すので、そこで閉じる。
  if (ev->events & (EPOLLIN | EPOLLHUP | EPOLLERR)) events |= LOOP_READ;
  if (ev->events & EPOLLOUT) events |= LOOP_WRITE;
  events &= w->events | LOOP_READ;  // 頼んでいない WRITE は渡さない（HUP・ERR は READ として渡す）
  if (events != 0) w->cb(loop, fd, events, w->arg);
}

int loop_run(struct loop *loop) {
  // 例: エコーサーバー。listen の fd と、接続 3 つを見張り、何も来ないとタイマーまで眠る
  //   周 | epoll_wait の待ち | 返った知らせ          | する事
  //   1  | 5000 ms（アイドルのタイマー）| fd 4（listen）が読める | accept して、新しい fd を見張る
  //   2  | 4990 ms         | fd 7 が読める          | 読んで、書く
  //   …
  struct epoll_event events[64];
  loop->stopped = 0;
  while (!loop->stopped && (loop->watch_count > 0 || loop->live_timers > 0)) {
    int timeout = next_timeout(loop);
    // ここでカーネルに入って眠る。見張っている fd のどれかが準備できるか、timeout が過ぎると戻る。
    int n = epoll_wait(loop->epoll_fd, events, 64, timeout);
    if (n < 0) {
      if (errno == EINTR) continue;  // シグナルで起こされた。やり直す
      return -1;
    }
    for (int i = 0; i < n && !loop->stopped; i++) dispatch_io(loop, &events[i]);
    run_due_timers(loop);
  }
  return 0;
}

void loop_stop(struct loop *loop) {
  loop->stopped = 1;
}

void loop_destroy(struct loop *loop) {
  if (loop == NULL) return;
  for (int i = 0; i < loop->heap_count; i++) free(loop->heap[i]);
  free(loop->heap);
  free(loop->watchers);
  close(loop->epoll_fd);
  free(loop);
}
