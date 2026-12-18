// p25-thread_pool のスターター（make validate で、テストが失敗することを確かめる）。
#include "thread_pool.h"

struct pool *pool_create(int threads, int capacity) { (void)threads; (void)capacity; return NULL; }
int pool_submit(struct pool *pool, void (*fn)(void *), void *arg) { (void)pool; (void)fn; (void)arg; return -1; }
int pool_try_submit(struct pool *pool, void (*fn)(void *), void *arg) { (void)pool; (void)fn; (void)arg; return -1; }
void pool_shutdown(struct pool *pool) { (void)pool; }
size_t pool_shutdown_now(struct pool *pool) { (void)pool; return 0; }
void pool_destroy(struct pool *pool) { (void)pool; }
