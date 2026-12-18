// 不具合 4: 構造体の中の配列のはみ出しで、隣の欄が書き換わる。ASan は見つけない。調べる道具: gdb の watchpoint。
// -DFIXED で直した版になる。
#include <stdio.h>

typedef struct {
  int scores[4];  // 4 人の点数（16 バイト）
  int total;      // 合計。構造体の中では scores のすぐ後ろに置かれる（この環境では。間に詰め物が入りうるのは規格上の話）
} board;

int main(void) {
  // 例: 点数 10・20・30・40、合計は 100 になるはず
  board b = {{0, 0, 0, 0}, 0};
  int input[] = {10, 20, 30, 40};

  // 合計を先に 0 から数える。
  for (int i = 0; i < 4; i++) b.total += input[i];

  // 点数を写す。不具合のある版は i <= 4 で 5 回まわり、scores[4]（配列の外 = total の箱）に 0 を書く。
  //   i = 4   scores[4] = 0 → total の箱が 100 から 0 に変わる
#ifdef FIXED
  for (int i = 0; i < 4; i++) b.scores[i] = input[i];
#else
  for (int i = 0; i <= 4; i++) b.scores[i] = (i < 4) ? input[i] : 0;
#endif

  printf("合計 %d（100 のはず）\n", b.total);
  return b.total == 100 ? 0 : 1;
}
