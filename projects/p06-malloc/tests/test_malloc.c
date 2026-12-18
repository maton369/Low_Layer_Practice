// p06-malloc のテスト。LD_PRELOAD=libft_malloc.so で実行する。
// 環境変数 MALLOC_TEST_REFERENCE=1 のときは、glibc の malloc で汎用の検査だけを行う（make validate）。
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/check.h"

// calloc のあふれの検査で、わざと巨大な大きさを渡すので、このファイルだけ大きさの警告を外す。
#pragma GCC diagnostic ignored "-Walloc-size-larger-than="

// libft_malloc.so（または参照の shim）が定義する。テストのリンク時にはないので弱いシンボルにし、
// 実行時に LD_PRELOAD したライブラリから解決させる（見つからなければ NULL）。
void show_alloc_mem(void) __attribute__((weak));

static uint64_t rng = 0x9E3779B97F4A7C15u;
static uint64_t next_rand(void) {
  rng ^= rng << 13;
  rng ^= rng >> 7;
  rng ^= rng << 17;
  return rng;
}

static void test_uses_preloaded(void) {
  if (getenv("MALLOC_TEST_REFERENCE")) return;
  // 関数ポインタを void * に変換するのは ISO C では許されないので、dlsym で void * として受け取る。
  void *addr = dlsym(RTLD_DEFAULT, "malloc");
  Dl_info info;
  CHECK(addr && dladdr(addr, &info) != 0 && info.dli_fname && strstr(info.dli_fname, "libft_malloc") != NULL);
}

static void test_basic(void) {
  size_t sizes[] = {0, 1, 7, 16, 24, 100, 128, 1000, 1024, 4096, 10000, 100000, 1 << 20, 10 << 20};
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    size_t n = sizes[i];
    unsigned char *p = malloc(n);
    if (n) CHECK(p != NULL);
    if (!p) continue;
    CHECK(((uintptr_t)p & 15) == 0);  // 16 バイト境界
    memset(p, (int)(n & 0xff), n);
    for (size_t k = 0; k < n; k += (n / 7) + 1) CHECK(p[k] == (unsigned char)(n & 0xff));
    free(p);
  }
  free(NULL);  // 何もしない
}

static void test_no_overlap(void) {
  enum { N = 2000 };
  static unsigned char *ptrs[N];
  static size_t lens[N];
  for (int i = 0; i < N; i++) {
    lens[i] = 1 + next_rand() % (i % 10 == 0 ? 50000 : 300);  // 小・中・大を混ぜる
    ptrs[i] = malloc(lens[i]);
    CHECK(ptrs[i] != NULL);
    if (ptrs[i]) memset(ptrs[i], i & 0xff, lens[i]);
  }
  for (int i = 0; i < N; i++)
    if (ptrs[i])
      for (size_t k = 0; k < lens[i]; k += 13) CHECK(ptrs[i][k] == (unsigned char)(i & 0xff));  // 他の書き込みで壊れていない
  for (int i = 0; i < N; i += 2) free(ptrs[i]);
  for (int i = 0; i < N; i += 2) {
    ptrs[i] = malloc(lens[i]);
    if (ptrs[i]) memset(ptrs[i], i & 0xff, lens[i]);
  }
  for (int i = 0; i < N; i++)
    if (ptrs[i]) {
      CHECK(ptrs[i][lens[i] - 1] == (unsigned char)(i & 0xff));
      free(ptrs[i]);
    }
}

static void test_realloc(void) {
  char *p = realloc(NULL, 10);  // malloc と同じ
  CHECK(p != NULL);
  if (!p) return;
  memcpy(p, "123456789", 10);
  for (size_t n = 20; n < 200000; n = n * 3 + 1) {  // 伸ばしても先頭の内容は保たれる
    char *q = realloc(p, n);
    CHECK(q != NULL);
    if (!q) return;
    p = q;
    CHECK(memcmp(p, "123456789", 10) == 0);
    memset(p + 10, 'x', n - 10);
  }
  char *s = realloc(p, 5);  // 縮める
  CHECK(s != NULL && memcmp(s, "12345", 5) == 0);
  free(s);
}

static void test_calloc(void) {
  size_t n = 5000;
  for (int r = 0; r < 3; r++) {  // 解放したブロックの再利用でも 0 で埋まっている
    unsigned char *p = calloc(n, 3);
    CHECK(p != NULL);
    if (!p) return;
    size_t nonzero = 0;
    for (size_t i = 0; i < n * 3; i++) nonzero += p[i] != 0;
    CHECK(nonzero == 0);
    memset(p, 0xAB, n * 3);
    free(p);
  }
  CHECK(calloc(SIZE_MAX / 2, 4) == NULL);
}

static void *worker(void *arg) {
  uint64_t s = (uint64_t)(uintptr_t)arg * 0x9E3779B97F4A7C15u + 1;
  void *slots[64] = {0};
  for (int i = 0; i < 20000; i++) {
    s ^= s << 13, s ^= s >> 7, s ^= s << 17;
    int k = (int)(s % 64);
    if (slots[k]) {
      if (*(uint64_t *)slots[k] != (uint64_t)(uintptr_t)slots[k]) return (void *)1;  // 他のスレッドに壊された
      free(slots[k]);
      slots[k] = NULL;
    } else {
      size_t n = 8 + s % 2000;
      slots[k] = malloc(n);
      if (!slots[k]) return (void *)1;
      *(uint64_t *)slots[k] = (uint64_t)(uintptr_t)slots[k];
    }
  }
  for (int k = 0; k < 64; k++) free(slots[k]);
  return NULL;
}

static void test_threads(void) {
  pthread_t t[8];
  for (int i = 0; i < 8; i++) pthread_create(&t[i], NULL, worker, (void *)(uintptr_t)(i + 1));
  for (int i = 0; i < 8; i++) {
    void *r;
    pthread_join(t[i], &r);
    CHECK(r == NULL);
  }
}

static void test_show_alloc_mem(void) {
  void *a = malloc(42), *b = malloc(4242), *c = malloc(424242);
  CHECK(show_alloc_mem != NULL);
  if (!show_alloc_mem) return;
  fflush(stdout);
  show_alloc_mem();  // 形式は SUBJECT.md。ここでは落ちないことだけを確かめる（形式は目で確認する）
  fflush(stdout);
  free(a), free(b), free(c);
  CHECK(1);
}

int main(int argc, char **argv) {
  struct { const char *name; void (*f)(void); } groups[] = {
      {"preload", test_uses_preloaded}, {"basic", test_basic}, {"overlap", test_no_overlap},
      {"realloc", test_realloc},        {"calloc", test_calloc}, {"threads", test_threads},
      {"show", test_show_alloc_mem},
  };
  for (size_t g = 0; g < sizeof groups / sizeof *groups; g++) {
    int run = argc == 1;
    for (int i = 1; i < argc; i++) run |= strcmp(argv[i], groups[g].name) == 0;
    if (!run) continue;
    int before = check_failed;
    groups[g].f();
    printf("[%s] %s\n", check_failed == before ? " OK " : "FAIL", groups[g].name);
  }
  return check_report("p06-malloc");
}
