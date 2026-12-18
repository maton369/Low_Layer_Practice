// テスト用の子: 引数の終了コード（既定 3）ですぐに終わる。
#include <stdlib.h>

int main(int argc, char **argv) {
  return argc > 1 ? atoi(argv[1]) : 3;
}
