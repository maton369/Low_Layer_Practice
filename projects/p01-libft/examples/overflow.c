// 8 個の箱しかない配列に 9 バイト書く（範囲外の書き込み。未定義動作）。ASan がどう報告するかを見る。
// 実行: docker compose run --rm lab bash -c 'cd projects/p01-libft && make -s observe; ./build/overflow'
#include "libft.h"

int main(void) {
  char buf[8];
  ft_memset(buf, 'A', 9);  // 9 バイト目（buf[8]）は配列の外
  return buf[0];
}
