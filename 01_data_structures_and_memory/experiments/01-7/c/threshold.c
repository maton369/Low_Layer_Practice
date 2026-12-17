// 01-7 Step 3: glibc の malloc が、大きな確保を mmap で行うか、ヒープ（brk）から行うか。
// 01-1 で「realloc に任せると +4096 ずつ伸ばしても速く、mremap は呼ばれなかった」理由を確かめる。
//
// 確保したアドレスが、ヒープの末尾（sbrk(0)）より手前ならヒープから、遠く離れていれば mmap の領域から来ている。
#define _DEFAULT_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static void where(const char *label, void *p) {
  char *brk_end = sbrk(0);
  // ヒープは brk_end の手前に連続してある。mmap の領域は通常、共有ライブラリの近く（ずっと高いアドレス）。
  long diff = (long)((char *)p - brk_end);
  printf("%-34s %p  sbrk(0)=%p  %s\n", label, p, (void *)brk_end,
         (diff < 0 && diff > -(1L << 30)) ? "→ ヒープ（brk）" : "→ mmap の領域");
}

int main(void) {
  size_t mib = 1 << 20;
  void *a = malloc(mib);
  where("1 回目の malloc(1 MiB)", a);
  free(a);  // mmap で確保した領域を解放すると、しきい値が 1 MiB 程度まで上がる（動的しきい値、推測を確かめる）
  void *b = malloc(mib);
  where("解放後の 2 回目の malloc(1 MiB)", b);
  void *c = malloc(64 << 10);
  where("malloc(64 KiB)", c);
  void *d = malloc(64 << 20);
  where("malloc(64 MiB)", d);
  free(b);
  free(c);
  free(d);
  return 0;
}
