// 不具合 1: 終わりの 00 の箱を確保し忘れる（ヒープの範囲外の書き込み）。調べる道具: ASan。
// -DFIXED で直した版になる。
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *join(const char *a, const char *b) {
  // 例: a = "low"、b = "layer" → "lowlayer"（8 文字 + 00 で 9 バイト要る）

  // 確保する大きさ。00 の 1 バイトを足し忘れると 8 バイトになる。
#ifdef FIXED
  size_t size = strlen(a) + strlen(b) + 1;
#else
  size_t size = strlen(a) + strlen(b);
#endif

  // size バイトの箱をヒープ（malloc の領域）に確保する。
  //   out  | ? | ? | ? | ? | ? | ? | ? | ? |        8 バイト（不具合のある版）
  char *out = malloc(size);
  if (out == NULL) return NULL;

  // "low" を写す（00 も写す）。out[0]〜out[3]
  strcpy(out, a);

  // 続けて "layer" と 00 を写す。00 は out[8] に入る → 8 バイトの箱の外（不具合のある版）
  strcat(out, b);
  return out;
}

int main(void) {
  char *s = join("low", "layer");
  printf("%s\n", s);
  free(s);
  return 0;
}
