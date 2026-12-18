// libft の ft_strlen だけを使うプログラム。静的リンク・動的リンクで、何が実行ファイルに入るかを見る。
#include "libft.h"

int main(int argc, char **argv) {
  // 引数の長さを終了コードにする（例: ./main hello → 5）。
  return argc > 1 ? (int)ft_strlen(argv[1]) : 0;
}
