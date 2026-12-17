// overflow.c の修正版。入力の長さをバッファの大きさと比べてから扱う。
#include <stdio.h>
#include <string.h>

enum { NAME_MAX_LEN = 15 };  // buf は終端の NUL を含めて 16 バイト

// 戻り値: 0 = 表示した、-1 = 長すぎるので拒否した（切り詰めて表示すると、
// 呼び出し元が別の名前として扱う恐れがあるため、黙って切り詰めない）。
__attribute__((noinline)) int copy_name(const char *src) {
  char buf[NAME_MAX_LEN + 1];
  // 事前条件: src は NUL 終端（main の argv から来る）。
  size_t n = strlen(src);
  if (n > NAME_MAX_LEN) return -1;
  memcpy(buf, src, n + 1);
  printf("name: %s\n", buf);
  return 0;
}

__attribute__((noinline)) int handle(const char *src) {
  if (copy_name(src) != 0) {
    fprintf(stderr, "name too long (max %d)\n", NAME_MAX_LEN);
    return -1;
  }
  puts("handled");
  return 0;
}

int main(int argc, char **argv) {
  int rc = handle(argc > 1 ? argv[1] : "short");
  puts("done");
  return rc == 0 ? 0 : 1;
}
