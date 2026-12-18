// 読む順番 4/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/str.c
//   次に読む: src/gen.c
//   このファイルが使う: ctype.c の ft_isdigit（ft_atoi）、mem.c の ft_bzero（ft_calloc）
//   このファイルを使う: なし（ライブラリの中では呼ばれない）
//
// p01-libft: 文字列と数の変換、ゼロで埋めた確保。契約は include/libft.h、仕様は SUBJECT.md。
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>

#include "libft.h"

static int is_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }  // \t \n \v \f \r は 9〜13

int ft_atoi(const char *s) {
  // 先頭の空白を飛ばし、符号を 1 つ読み、続く数字を 10 進数として読む。数字以外で止まる。
  //
  // 例: ft_atoi("  -42abc")
  //
  //   i         0     1     2     3     4     5     6     7
  //   s        ' '   ' '   '-'   '4'   '2'   'a'   'b'   'c'
  //   段階      空白  空白  符号  数字  数字  止まる
  //   値                    負    -4    -42                       → -42 を返す
  //
  // 文字 '4' は箱の中では 0x34（52）。'4' − '0' = 52 − 48 = 4 で数字の値になる。
  // 1 桁読むごとに「今までの値 × 10 − 新しい桁」とする。
  //
  // 負の側で数える理由: int の範囲は −2147483648〜2147483647 で、負の側が 1 つ広い。
  // 正の側で 2147483648 まで数えてから符号を付けると、途中であふれる（符号付き整数のあふれは未定義動作）。
  // 範囲外の入力の結果は規定しない契約なので、範囲を出た時点で値を止める（未定義動作を避けるため）。
  size_t i = 0;
  while (is_space(s[i])) i++;
  int negative = 0;
  if (s[i] == '-' || s[i] == '+') negative = (s[i++] == '-');
  long neg_value = 0;  // 読んだ値を負の数で持つ。常に 0 以下。long は int より広いので、1 桁ぶんのはみ出しは表せる
  while (ft_isdigit(s[i])) {
    neg_value = neg_value * 10 - (s[i++] - '0');
    if (neg_value < INT_MIN) neg_value = (long)INT_MIN - 1;  // 範囲を出たら止める（結果は規定しない）
  }
  if (negative) return neg_value < INT_MIN ? INT_MIN : (int)neg_value;
  return -neg_value > INT_MAX ? INT_MAX : (int)-neg_value;
}

char *ft_itoa(int n) {
  // int を 10 進数の文字列にして、malloc した箱で返す。INT_MIN を含むすべての int に対応する。
  //
  // 例: ft_itoa(-305)
  //
  //   1. 桁数を数える: -305 → -30 → -3 → 0 で 3 桁。符号の 1 箱と 00 の 1 箱を足して 5 箱を確保
  //   2. 下の桁から、後ろの箱へ詰める
  //
  //   i         0     1     2     3     4
  //           +-----+-----+-----+-----+-----+
  //   str     | '-' | '3' | '0' | '5' |  00 |
  //           +-----+-----+-----+-----+-----+
  //   書く順    4     3     2     1     最初
  //
  //   n         -305      -30       -3
  //   n % 10    -5        0         -3      → 桁は −(n % 10) = 5, 0, 3
  //
  // n を正にしてから桁を出す方法は、INT_MIN（−2147483648）で失敗する。正の 2147483648 は int に入らない。
  // そのため n を負のまま割る。C の % は 0 の方向へ切り捨てるので、負の n では余りも負になる（C17 6.5.5）。
  size_t len = (n <= 0);  // 文字数（00 を除く）。0 は "0" の 1 箱、負なら '-' の 1 箱から数え始める
  for (int rest = n; rest != 0; rest /= 10) len++;
  char *str = malloc(len + 1);
  if (str == NULL) return NULL;
  str[len] = '\0';
  int negative = n < 0;
  if (n == 0) str[0] = '0';
  for (size_t pos = len; n != 0; n /= 10) {  // pos: 次に書く箱の 1 つ後ろ。後ろから前へ詰める
    int digit = n % 10;  // 負の n では -9〜0
    str[--pos] = (char)('0' + (digit < 0 ? -digit : digit));
  }
  if (negative) str[0] = '-';
  return str;
}

void *ft_calloc(size_t nmemb, size_t size) {
  // nmemb 個 × size バイトを確保して、すべて 0 にする。掛け算があふれるなら malloc を呼ばずに NULL。
  //
  // 掛け算の結果は size_t（64 ビット）に入る分しか残らない。入らない上位のビットは黙って捨てられる。
  //
  //   例: nmemb = 0x4000000000000001、size = 4
  //   本当の積   0x1 0000000000000004   （65 ビット必要）
  //   size_t     0x  0000000000000004   → 4 バイトしか確保されない
  //   呼び出し側は 0x4000000000000001 個の要素があると思って書き込み、確保した 4 バイトの外を壊す
  //
  // 掛ける前に「nmemb > SIZE_MAX / size」で調べる（割り算はあふれない）。
  // nmemb か size が 0 なら malloc(0) を返す（NULL か、free できる番地。どちらも契約どおり）。
  if (size != 0 && nmemb > SIZE_MAX / size) return NULL;
  void *mem = malloc(nmemb * size);
  if (mem != NULL) ft_bzero(mem, nmemb * size);
  return mem;
}
