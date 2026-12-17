// 01-7 Step 3: malloc に n バイトを頼んだとき、実際に使える大きさと、連続して確保したブロックのアドレスの間隔。
// 間隔 − 使える大きさ = ブロックごとの管理情報（ヘッダ）と詰め物。
#define _GNU_SOURCE
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
  size_t sizes[] = {1, 8, 16, 24, 25, 40, 100, 1000};
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    size_t n = sizes[i];
    char *a = malloc(n), *b = malloc(n);
    printf("malloc(%4zu): usable=%4zu  間隔=%4td  アドレスの下位 4 ビット=%lu\n", n, malloc_usable_size(a), b - a,
           (unsigned long)((uintptr_t)a & 15));
    // a と b は解放しない（解放すると次の確保で再利用され、間隔が測れないため）
  }
  return 0;
}
