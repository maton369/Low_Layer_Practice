// 読む順番 3/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/mem.c
//   次に読む: src/conv.c
//   このファイルが使う: mem.c の ft_memcpy（ft_strdup の中）
//   このファイルを使う: gen.c（ft_strlen・ft_strdup・ft_strchr）、put.c（ft_strlen）
//
// p01-libft: 文字列の関数。契約は include/libft.h、仕様は SUBJECT.md。
// メモリ・番地・ポインタの前提は docs/memory_basics.md、mem.c の図の読み方も同じ。
//
// C の文字列は「char の箱の列で、最後に 00（'\0'）の箱があるもの」。長さはどこにも保存されておらず、
// 00 を見つけるまで数えないと分からない。00 を書き忘れると、関数は隣の箱まで読み続ける。
//
// 文字の比較は mem.c と同じく unsigned char として行う（0x80 以上の文字で大小が逆にならないように）。
//
// size_t（このファイルの長さ・大きさ・位置はすべてこの型）
//   「バイトの数」や「箱の数」を表すための、符号のない（負にならない）整数の型。sizeof の結果もこの型。
//   この環境（aarch64 の Linux）では 8 バイトで、範囲は 0〜18446744073709551615（SIZE_MAX）。実行して確かめた値。
//
//     int     4 バイト  -2147483648 〜 2147483647      負もある。約 2GB を超える長さは表せない
//     size_t  8 バイト  0 〜 18446744073709551615      負はない。メモリのどんな大きさも表せる
//
//   長さに int を使わないのは、長さが負になることはなく、2GB を超える文字列もありうるため。
//
//   気をつける点: 負の数がないので、0 から 1 を引くと、いちばん大きい値に回り込む（エラーにならない）。
//
//     size_t size = 0;
//     size - 1        → 18446744073709551615（-1 にはならない）
//
//   そのため ft_strlcpy は size - 1 を使う前に size > 0 を確かめ、ft_strlcat は size の中に 00 がない場合を先に返す。
//   mem.c の ft_memmove の「i > 0 で止めて i - 1 を添字にする」ループも、同じ理由（i >= 0 は常に真になる）。
#include <stdint.h>
#include <stdlib.h>

#include "libft.h"

size_t ft_strlen(const char *s) {
  // 00 の前までの箱の数を返す。00 自身は数えない。
  //
  // 例: ft_strlen("hi!")
  //
  //   i         0     1     2     3
  //           +-----+-----+-----+-----+
  //   s       | 'h' | 'i' | '!' |  00 |
  //           +-----+-----+-----+-----+
  //                               ^ i = 3 で 00 を見つけて止まる → 3 を返す
  size_t len = 0;
  while (s[len] != '\0') len++;
  return len;
}

size_t ft_strlcpy(char *dst, const char *src, size_t size) {
  // src を dst に写す。dst の箱は size 個しかないとして、最大 size - 1 文字と 00 を書く。
  // 戻り値は常に strlen(src)。戻り値 >= size なら、切り詰められた（全部は入らなかった）と分かる。
  // size == 0 なら dst に何も書かない（00 を書く箱もない）。
  //
  // 例: ft_strlcpy(dst, "hello", 4)    dst の箱は 4 個
  //
  //   i         0     1     2     3
  //           +-----+-----+-----+-----+
  //   dst 後  | 'h' | 'e' | 'l' |  00 |
  //           +-----+-----+-----+-----+
  //            <- size - 1 = 3 -> ^ 最後の箱には必ず 00
  //   戻り値 5（"hello" の長さ）。5 >= 4 なので、"lo" が入らなかったと呼び出し側が判定できる
  size_t src_len = ft_strlen(src);
  if (size > 0) {  // size == 0 で size - 1 を計算すると SIZE_MAX に回り込む（冒頭の size_t の説明）
    size_t copy_len = (src_len < size - 1) ? src_len : size - 1;  // 写す文字数（00 の箱を 1 つ残す）
    for (size_t i = 0; i < copy_len; i++) dst[i] = src[i];
    dst[copy_len] = '\0';
  }
  return src_len;
}

size_t ft_strlcat(char *dst, const char *src, size_t size) {
  // dst の文字列の後ろに src をつなげる。dst の箱は全部で size 個（今ある文字も含む）。
  // 戻り値は「作ろうとした文字列の長さ」= 最初の dst の長さ + strlen(src)。>= size なら切り詰め。
  //
  // 例: ft_strlcat(dst, "cdefg", 6)    dst = "ab"
  //
  //   i         0     1     2     3     4     5
  //           +-----+-----+-----+-----+-----+-----+
  //   前      | 'a' | 'b' |  00 |  ?  |  ?  |  ?  |
  //           +-----+-----+-----+-----+-----+-----+
  //   後      | 'a' | 'b' | 'c' | 'd' | 'e' |  00 |
  //           +-----+-----+-----+-----+-----+-----+
  //                        <---- src の先頭 3 文字 ---> 全体で size - 1 = 5 文字まで
  //   戻り値 2 + 5 = 7。7 >= 6 なので "fg" が入らなかった
  //
  // size の箱の中に 00 がない（dst がすでに size 文字以上）ときは、dst を変えずに size + strlen(src) を返す。
  // そのため dst の長さは、size の範囲の中だけで数える（範囲の外を読まない）。
  size_t dst_len = 0;
  while (dst_len < size && dst[dst_len] != '\0') dst_len++;
  size_t src_len = ft_strlen(src);
  if (dst_len == size) return size + src_len;
  size_t i = 0;
  while (src[i] != '\0' && dst_len + i < size - 1) {
    dst[dst_len + i] = src[i];
    i++;
  }
  dst[dst_len + i] = '\0';
  return dst_len + src_len;
}

char *ft_strchr(const char *s, int c) {
  // s の中で、(char)c と等しい最初の箱の番地を返す。なければ NULL。
  // c == '\0' なら、終わりの 00 の箱の番地を返す（00 も文字列の一部として探す）。
  //
  // 例: ft_strchr("abca", 'a') → 番地 s + 0、ft_strchr("abca", '\0') → 番地 s + 4
  //
  //   i         0     1     2     3     4
  //           +-----+-----+-----+-----+-----+
  //   s       | 'a' | 'b' | 'c' | 'a' |  00 |
  //           +-----+-----+-----+-----+-----+
  //             ^ 'a'                   ^ '\0'
  char target = (char)c;
  for (size_t i = 0;; i++) {
    if (s[i] == target) return (char *)(uintptr_t)(s + i);  // 標準の strchr と同じく const を外す
    if (s[i] == '\0') return NULL;
  }
}

char *ft_strrchr(const char *s, int c) {
  // ft_strchr の最後に見つかる版。上の例で 'a' なら番地 s + 3 を返す。
  // 前から最後まで見て、見つかるたびに覚え直す（長さを先に数えて後ろから探す方法もある）。
  char target = (char)c;
  const char *last_found = NULL;
  for (size_t i = 0;; i++) {
    if (s[i] == target) last_found = s + i;
    if (s[i] == '\0') return (char *)(uintptr_t)last_found;
  }
}

int ft_strncmp(const char *a, const char *b, size_t n) {
  // 先頭から最大 n 文字を unsigned char として比べる。違う箱か、どちらかの 00 で止まる。
  //
  // 例: ft_strncmp("abc", "abd", 3) → 'c' − 'd' = −1（負）、ft_strncmp("abc", "abd", 2) → 0
  //
  //   i         0     1     2
  //   a        'a'   'b'   'c'
  //   b        'a'   'b'   'd'
  //   比較      =     =     違う → 差を返す。n = 2 なら i = 2 は見ないので 0
  for (size_t i = 0; i < n; i++) {
    unsigned char a_byte = (unsigned char)a[i], b_byte = (unsigned char)b[i];
    if (a_byte != b_byte) return a_byte - b_byte;
    if (a_byte == '\0') return 0;  // 両方とも 00（a_byte == b_byte なので）
  }
  return 0;
}

char *ft_strnstr(const char *hay, const char *needle, size_t len) {
  // hay の先頭 len 文字の中に needle が丸ごと入っている最初の位置を返す。needle が "" なら hay。
  //
  // 例: hay = "Foo Bar Baz"、needle = "Bar"
  //
  //   i         0   1   2   3   4   5   6   7   8   9   10
  //   hay       F   o   o   _   B   a   r   _   B   a   z     （_ は空白）
  //   len = 7   <---- 見てよい範囲 hay[0]〜hay[6] ---->       i = 4 から "Bar" が収まる → hay + 4
  //   len = 6   <---- hay[0]〜hay[5] ---->                    'r'（i = 6）が範囲外 → NULL
  //
  // 一致に失敗したら、次の開始位置（i + 1）からやり直す。
  //
  //   hay = "aaab"、needle = "aab"
  //   i = 0   a a a     3 文字目で失敗（'a' と 'b'）
  //   i = 1     a a b   一致 → hay + 1（失敗した位置 i = 2 へ飛ぶと見逃す）
  size_t needle_len = ft_strlen(needle);
  if (needle_len == 0) return (char *)(uintptr_t)hay;
  for (size_t i = 0; i < len && hay[i] != '\0'; i++) {  // i は needle を当てる開始位置
    if (needle_len > len - i) return NULL;  // 残りの範囲に needle が収まらない
    size_t matched = 0;  // i から何文字一致したか
    while (matched < needle_len && hay[i + matched] == needle[matched]) matched++;
    if (matched == needle_len) return (char *)(uintptr_t)(hay + i);
  }
  return NULL;
}

char *ft_strdup(const char *s) {
  // s を malloc した新しい箱の列に写して返す。箱は strlen(s) + 1 個（00 の分）。
  // 戻り値の持ち主は呼び出し側で、free する責任も呼び出し側に移る。malloc が失敗したら NULL。
  //
  //   s            番地 080   | 'h' | 'i' |  00 |
  //   戻り値        番地 2a0   | 'h' | 'i' |  00 |    ← malloc で新しく確保した、別の 3 個の箱
  size_t size = ft_strlen(s) + 1;  // 00 の箱を含めた箱の数
  char *copy = malloc(size);
  if (copy == NULL) return NULL;
  ft_memcpy(copy, s, size);
  return copy;
}
