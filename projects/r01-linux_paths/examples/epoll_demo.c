// epoll_demo.c: epoll_wait で眠っているプロセスが、パイプへの書き込みで起こされる順を見る。
//
// 読む順番
//   前: docs/epoll.md（ep_insert が、パイプの待ち行列に ep_poll_callback を登録する。ep_poll が眠る）
//   次: examples/run_observe.sh の 2 節（ftrace で ep_ptable_queue_proc・ep_poll_callback・ep_send_events を記録する）
//
// 例（時刻は 1 回の実行の例）:
//
//   時刻     親（epoll_wait する）                       子（200 ms 後に書く）
//   ──────  ──────────────────────────────────────────  ──────────────────────────────────
//   0 ms    epoll_ctl(ADD, パイプの読み口)
//           → ep_insert → ep_ptable_queue_proc
//             （パイプの待ち行列に、ep_poll_callback を登録）
//   0 ms    epoll_wait → ep_poll → 準備のできた fd が無い
//           → ep->wq に自分を入れて眠る
//   200 ms                                              write(パイプの書き口, "x")
//                                                       → pipe_write → パイプの待ち行列を起こす
//                                                       → ep_poll_callback（子の文脈で動く）
//                                                         → rdllist に足す → ep->wq を起こす
//   200 ms  起きる → ep_send_events → 1 件を返す
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int marker_fd = -1;

// ftrace の記録に区切りを書く（cow_demo.c と同じ）
static void mark(const char *text)
{
    if (marker_fd >= 0 && write(marker_fd, text, strlen(text)) < 0) {
        marker_fd = -1;
    }
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

int main(void)
{
    marker_fd = open("/sys/kernel/tracing/trace_marker", O_WRONLY);

    // pipe_fds[0] = 読み口（例 fd 4）、pipe_fds[1] = 書き口（例 fd 5）
    int pipe_fds[2];
    if (pipe(pipe_fds) < 0) {
        perror("pipe");
        return 1;
    }
    int epfd = epoll_create1(0);
    if (epfd < 0) {
        perror("epoll_create1");
        return 1;
    }

    // 読み口を、読めるようになったら知らせる（EPOLLIN）として登録する。
    // カーネルの中で ep_insert → ep_item_poll → pipe_poll → poll_wait → ep_ptable_queue_proc が動き、
    // パイプの待ち行列に ep_poll_callback が入る（以後、パイプの状態が変わるたびに呼ばれる）
    struct epoll_event want = {.events = EPOLLIN, .data.fd = pipe_fds[0]};
    mark("epoll: ctl add");
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, pipe_fds[0], &want) < 0) {
        perror("epoll_ctl");
        return 1;
    }

    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        return 1;
    }
    if (child == 0) {
        // 子: 親が眠るまで待ってから、1 バイト書く
        usleep(200 * 1000);
        mark("epoll: child write");
        if (write(pipe_fds[1], "x", 1) != 1) {
            perror("write");
        }
        _exit(0);
    }

    double start = now_ms();
    struct epoll_event got;
    mark("epoll: wait start");
    // まだ何も書かれていないので、ep_poll は ep->wq に入って眠る（上限 2000 ms）
    int ready = epoll_wait(epfd, &got, 1, 2000);
    mark("epoll: wait done");
    double waited = now_ms() - start;
    printf("epoll_wait returned %d after %.0f ms (fd %d %s)\n", ready, waited, got.data.fd,
           (ready == 1 && (got.events & EPOLLIN)) ? "readable" : "-");

    waitpid(child, NULL, 0);
    return ready == 1 ? 0 : 1;
}
