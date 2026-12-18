// show_alloc_mem の形を見る（SUBJECT.md の例と同じ 3 つの確保）。LD_PRELOAD で動かす。
#include <stdlib.h>

#include "ft_malloc.h"

// show_alloc_mem は glibc にないので、弱いシンボルにしてリンクを通す（実行時に LD_PRELOAD の libft_malloc.so のものに結び付く）。
#pragma weak show_alloc_mem

// 確保した番地を volatile の変数に置く。番地がどこにも渡らないと、GCC は最適化（-O2）で
// malloc と free の組を「何もしない」として消してしまう（最初はそれで Total : 0 bytes になった）。
static void *volatile keep[3];

int main(void) {
  keep[0] = malloc(42);
  keep[1] = malloc(4242);
  keep[2] = malloc(424242);
  if (show_alloc_mem) show_alloc_mem();
  for (int i = 0; i < 3; i++) free(keep[i]);
  return 0;
}
