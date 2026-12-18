// メモリと番地を実際に表示する（docs/memory_basics.md の実行例）。
// 実行: docker compose run --rm lab bash -c 'cd projects/p01-libft && make -s examples && ./build/addresses'
//
// 番地の値は実行のたびに変わる（ASLR: スタックなどの配置を毎回ずらす OS の仕組み）。
// 変わらないのは「並び方」: buf[i] の番地は buf の番地 + i、int の番地は 4 ずつ進む、など。
#include <stdio.h>
#include <string.h>

static void dump(const char *label, const unsigned char *p, size_t n) {
  printf("%s\n", label);
  for (size_t i = 0; i < n; i++) {
    unsigned char c = p[i];
    printf("  番地 %p  [%zu]  0x%02x  %c\n", (const void *)(p + i), i, c, (c >= 0x20 && c < 0x7f) ? c : '.');
  }
}

int main(void) {
  // 1. 配列: 隣り合う番地に 1 バイトずつ並ぶ
  unsigned char buf[8] = "hello";  // 残りの 3 バイトは 0（初期化子が足りない要素は 0）
  dump("1. unsigned char buf[8] = \"hello\" の中身", buf, sizeof buf);

  // 2. ポインタ: 番地を入れた変数。ポインタ自身もメモリのどこかにある
  unsigned char *p = buf;
  printf("\n2. unsigned char *p = buf;\n");
  printf("  p の値（指している番地） = %p\n", (void *)p);
  printf("  p 自身が置かれている番地 = %p（p は %zu バイトの変数）\n", (void *)&p, sizeof p);
  printf("  p + 3 = %p、p[3] = '%c'（p[3] は *(p + 3) と同じ）\n", (void *)(p + 3), p[3]);

  // 3. 型によって「+1」で進む量が違う
  int arr[3] = {10, 20, 30};
  int *q = arr;
  printf("\n3. int *q = arr;（int は %zu バイト）\n", sizeof(int));
  printf("  q = %p、q + 1 = %p（差 %td バイト）\n", (void *)q, (void *)(q + 1), (char *)(q + 1) - (char *)q);

  // 4. int 1 つも、1 バイトずつ見ると 4 つの箱（この CPU は小さい桁から置く: リトルエンディアン）
  int x = 0x11223344;
  dump("\n4. int x = 0x11223344 を unsigned char として 1 バイトずつ見る", (const unsigned char *)&x, sizeof x);

  // 5. memset が変えるのは、渡した番地から n バイトだけ
  memset(buf, 'A', 3);
  dump("\n5. memset(buf, 'A', 3) の後", buf, sizeof buf);

  // 6. 重なる範囲のコピー: buf の 0〜3 番目を 2〜5 番目へ（dst が src の 2 バイト後ろ）
  memcpy(buf, "abcd", 4);
  memmove(buf + 2, buf, 4);
  dump("\n6. buf = \"abcd..\" にして memmove(buf + 2, buf, 4) の後", buf, 6);

  // 7. 文字とバイト: 文字は箱の中では数。C の 'A' は int 型の定数
  printf("\n7. 文字とバイト\n");
  printf("  sizeof(char) = %zu、sizeof('A') = %zu（C では 'A' は int）、'A' == 65 は %d\n", sizeof(char), sizeof('A'), 'A' == 65);
  const char sample[] = "Az0 !";
  for (size_t i = 0; i < sizeof sample - 1; i++)
    printf("  文字 '%c' → 箱の中の数 %3d（0x%02x）\n", sample[i], sample[i], (unsigned char)sample[i]);
  const char jp[] = "あ";  // ソースは UTF-8。日本語の 1 文字は複数のバイトになる
  printf("  \"あ\" は %zu バイト:", sizeof jp - 1);
  for (size_t i = 0; i < sizeof jp - 1; i++) printf(" 0x%02x", (unsigned char)jp[i]);
  printf("\n");
  int ci = 'A';
  dump("  int ci = 'A' の 4 バイト", (const unsigned char *)&ci, sizeof ci);

  // 8. mem.c の最初の 2 行: void * を unsigned char * に入れても番地は同じ。int を unsigned char にすると下位 8 ビットだけ残る
  void *s = buf;
  unsigned char *q8 = s;
  printf("\n8. void *s = buf; unsigned char *p = s;\n");
  printf("  s = %p、p = %p（同じ番地。コピーされるのは番地だけ）\n", s, (void *)q8);
  int cs[] = {'A', 0x141, -1, 255, 256};
  for (size_t i = 0; i < sizeof cs / sizeof *cs; i++) {
    int c = cs[i];
    unsigned char v = (unsigned char)c;
    dump("", (const unsigned char *)&c, sizeof c);
    printf("  ↑ int c = %d（0x%x）の 4 バイト → (unsigned char)c = %u（0x%02x）\n", c, (unsigned)c, v, v);
  }
  return 0;
}
