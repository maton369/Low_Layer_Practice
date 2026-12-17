// 00-3 Investigate: 名前を表示するだけのプログラムが、長い入力で異常終了する。
// 意図的にスタックバッファオーバーフローを含む（観測用。実際のコードでは strcpy を使わない）。
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) void copy_name(const char *src) {
  char buf[16];
  strcpy(buf, src);  // src の長さを検査していない
  printf("name: %s\n", buf);
}

__attribute__((noinline)) void handle(const char *src) {
  copy_name(src);
  puts("handled");
}

int main(int argc, char **argv) {
  handle(argc > 1 ? argv[1] : "short");
  puts("done");
  return 0;
}
