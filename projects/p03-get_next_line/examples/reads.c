// read(2) が返すバイト数と、static 変数の置き場所を表示する（docs/read_basics.md の実行例）。
// 実行: docker compose run --rm lab bash -c 'cd projects/p03-get_next_line && make -s examples && ./build/reads'
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int counter_in_static;  // 関数の外の static 変数（プログラムの最初から最後まである）

static void show_read(int fd, size_t ask) {
  char buf[64];
  ssize_t got = read(fd, buf, ask);
  printf("  read(fd, buf, %zu) = %zd", ask, got);
  if (got > 0) {
    printf("  中身 \"");
    for (ssize_t i = 0; i < got; i++) printf(buf[i] == '\n' ? "\\n" : "%c", buf[i]);
    printf("\"");
  }
  printf("\n");
}

static int *where_is_static(void) {
  static int calls = 0;  // 関数の中の static 変数。呼び出しが終わっても値が残る
  calls++;
  return &calls;
}

int main(void) {
  // 1. ファイル: 頼んだ数（5）ずつ返り、終わりで少なくなり、最後は 0（EOF）
  char path[] = "/tmp/reads_XXXXXX";
  int fd = mkstemp(path);
  unlink(path);
  if (write(fd, "hello\nworld\n", 12) != 12) return 1;
  lseek(fd, 0, SEEK_SET);
  printf("1. ファイル \"hello\\nworld\\n\"（12 バイト）を 5 バイトずつ\n");
  for (int k = 0; k < 4; k++) show_read(fd, 5);
  close(fd);

  // 2. pipe: 書かれている分だけ返る（頼んだ数より少なくても返る）
  int p[2];
  if (pipe(p) != 0) return 1;
  printf("\n2. pipe に \"par\" と \"tial\\nrest\" を書いてから 42 バイトを頼む\n");
  if (write(p[1], "par", 3) != 3 || write(p[1], "tial\nrest", 9) != 9) return 1;
  show_read(p[0], 42);
  printf("   さらに \"!\" を書いて 42 バイトを頼む\n");
  if (write(p[1], "!", 1) != 1) return 1;
  show_read(p[0], 42);
  close(p[1]);
  printf("   書き手を閉じてから頼む\n");
  show_read(p[0], 42);
  close(p[0]);

  // 3. static 変数とふつうの変数の置き場所
  int on_stack = 0;
  int *heap = malloc(sizeof *heap);
  printf("\n3. 置き場所\n");
  printf("  関数の中の static 変数 calls    %p（2 回呼んでも同じ番地、値は %d）\n", (void *)where_is_static(), *where_is_static());
  printf("  関数の外の static 変数          %p\n", (void *)&counter_in_static);
  printf("  関数の中のふつうの変数（スタック）%p\n", (void *)&on_stack);
  printf("  malloc した箱（ヒープ）          %p\n", (void *)heap);
  free(heap);
  return 0;
}
