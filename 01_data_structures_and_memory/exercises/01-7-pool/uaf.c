// プールの解放後の使用を ASan が検出するかの確認（run.sh で、失敗することを期待して実行する）。
#include <stdio.h>
#include <string.h>

#include "alloc.h"

int main(void) {
  struct pool p;
  if (pool_init(&p, 32, 16) != 0) return 2;
  char *x = pool_alloc(&p);
  pool_free(&p, x);
  memset(x + 8, 1, 8);  // 解放した枠への書き込み（先頭 8 バイトは free list のポインタ）
  puts("not detected");
  pool_destroy(&p);
  return 0;
}
