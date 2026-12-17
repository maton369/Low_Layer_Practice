// 00-5 Step 3: コンパイル → アセンブル → リンクの各段階で、シンボルと再配置を観測する。
#include <stdio.h>

int counter = 1;               // 初期値あり → .data、外部から見えるシンボル
int zeroed;                    // 初期値なし → .bss（ファイルには中身を持たない）
static int hidden = 2;         // static → このファイルの中だけのシンボル（ローカル）
const char greeting[] = "hi";  // const → .rodata

int add(int a, int b);         // util.c で定義する。main.o の時点では未定義

static int twice(int x) { return x * 2; }

int main(void) {
  counter = add(counter, twice(hidden));
  printf("%s %d %d\n", greeting, counter, zeroed);
  return 0;
}
