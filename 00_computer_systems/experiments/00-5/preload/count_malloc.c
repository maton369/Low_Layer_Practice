// 00-5 Step 3: LD_PRELOAD で malloc を差し替え、呼び出し回数を数える（シンボルの割り込み、interposition）。
// 動的リンカは LD_PRELOAD のライブラリを先に探すので、プログラムの malloc 呼び出しはここに来る。
// 本物の malloc は dlsym(RTLD_NEXT, ...) で「次に見つかる定義」（glibc）を取り出して呼ぶ。
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stddef.h>
#include <stdio.h>
#include <unistd.h>

static void *(*real_malloc)(size_t);
static unsigned long calls;

void *malloc(size_t n) {
  if (!real_malloc) real_malloc = (void *(*)(size_t))dlsym(RTLD_NEXT, "malloc");
  calls++;
  return real_malloc(n);
}

// プロセスの終了時に呼ばれる（.fini_array に登録される）。
// printf は内部で malloc を呼びうるので、ここでは使わず write で出す。
__attribute__((destructor)) static void report(void) {
  char buf[64];
  int len = snprintf(buf, sizeof buf, "[count_malloc] malloc calls: %lu\n", calls);
  if (len > 0) (void)!write(2, buf, (size_t)len);
}
