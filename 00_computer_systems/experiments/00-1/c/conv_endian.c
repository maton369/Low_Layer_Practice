// 予測 3-2（整数拡張）と 5-3（実行環境のエンディアン）、Q2-2（通常の算術変換）を観測する。
#include <stdint.h>
#include <stdio.h>

// 式の型名を返す。C には実行時の型情報がないため、_Generic でコンパイル時に型を判定する。
#define TYPE_NAME(e) _Generic((e), \
    uint8_t: "uint8_t", int: "int", unsigned int: "unsigned int", default: "other")

int main(void) {
  uint8_t a = 200, b = 100;
  uint8_t c = a + b; // int の 300 が uint8_t に変換される（符号なしへの変換は 2^8 を法とする）
  printf("[3-2] a + b: type=%s value=%d / uint8_t c = a + b -> %u\n", TYPE_NAME(a + b), a + b, c);

  // -Wsign-compare が警告する比較。観測のためにそのまま書く。
  printf("[Q2-2] -1 < 0u -> %d\n", -1 < 0u);

  uint32_t one = 1;
  printf("[5-3] ((uint8_t*)&one)[0] -> %u\n", ((uint8_t *)&one)[0]);

  // メモリ上のバイト順をそのまま表示する。uint8_t* での読み出しは strict aliasing の例外として許される。
  uint32_t v = 0x12345678;
  const uint8_t *p = (const uint8_t *)&v;
  printf("[Q3] 0x12345678 in memory: %02x %02x %02x %02x\n", p[0], p[1], p[2], p[3]);
  return 0;
}
