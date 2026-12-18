// p26-event_loop のスターター（make validate で、テストが失敗することを確かめる）。
#include <stddef.h>

#include "event_loop.h"

struct loop *loop_create(void) { return NULL; }
int loop_watch(struct loop *l, int fd, unsigned e, loop_io_cb cb, void *a) { (void)l; (void)fd; (void)e; (void)cb; (void)a; return -1; }
int loop_unwatch(struct loop *l, int fd) { (void)l; (void)fd; return -1; }
long loop_add_timer(struct loop *l, int64_t d, loop_timer_cb cb, void *a) { (void)l; (void)d; (void)cb; (void)a; return -1; }
int loop_cancel_timer(struct loop *l, long id) { (void)l; (void)id; return -1; }
int loop_run(struct loop *l) { (void)l; return -1; }
void loop_stop(struct loop *l) { (void)l; }
int64_t loop_now(void) { return 0; }
void loop_destroy(struct loop *l) { (void)l; }
