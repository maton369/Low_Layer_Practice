// 読む順番 2/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/ctype.c
//   次に読む: src/str.c
//   このファイルが使う: なし（ほかのファイルの関数を呼ばない）
//   このファイルを使う: str.c（ft_strdup が ft_memcpy）、conv.c（ft_calloc が ft_bzero）、gen.c（ft_substr・ft_strjoin が ft_memcpy）
//
// p01-libft: メモリの関数。契約は include/libft.h、仕様は SUBJECT.md。
// メモリ・番地・ポインタの前提は docs/memory_basics.md（図と実際の番地の表示）。
// 各関数の最初の `unsigned char *p = s;` と `unsigned char v = (unsigned char)c;` の意味は、ft_memset の中のコメント。
//
// どの関数も void * を unsigned char * として 1 バイトずつ扱う。
// unsigned char は値の表現にパディングビットがなく、どんなオブジェクトのバイトも読み書きしてよい型（C17 6.2.6.1）。
// 符号付きの char で比べると、0x80 以上のバイトが負の値になり、memcmp の符号が逆になる（SUBJECT.md の問い 3）。
//
// 図の番地は下 3 桁だけを書く（例: 080 は 0x...080）。memset・memchr・memmove の例は
// examples/addresses.c を実際に動かした結果と同じ番地、memcpy・memcmp の番地と値は説明用の例。
#include <stdint.h>

#include "libft.h"

// @brief s から n バイトを、c を unsigned char に変換した値で埋めて s を返す。
// c は int だが、下位 8 ビットだけを使う（'A' なら 0x41）。
//
// 例: memset(buf, 'A', 3)    buf = "hello"、s = 080
//
//   番地      080   081   082   083   084
//           +-----+-----+-----+-----+-----+
//   前      | 'h' | 'e' | 'l' | 'l' | 'o' |
//           +-----+-----+-----+-----+-----+
//   後      | 'A' | 'A' | 'A' | 'l' | 'o' |
//           +-----+-----+-----+-----+-----+
//            ^^^^^^^^^^^^^^^^^
//            p[0]〜p[n-1] の 3 バイトだけ書く。s + n（083）は範囲外
void *ft_memset(void *s, int c, size_t n) {
  // 次の 2 行は、メモリに書く前の準備（まだどの箱にも書かない）。ほかの関数の最初の行も同じ考え方。
  //
  // 1 行目: 同じ番地を「1 バイトずつの箱の列」として見るポインタ p を作る。
  //   s は void * なので、番地は持っているが、そこに何バイトの何があるかを知らない。s[i] も s + 1 も書けない。
  //   同じ番地を unsigned char * の p に入れると、p[i] は「番地 s + i の 1 バイトの箱（0〜255）」になる。
  //
  //     引数 s（void *）           中身: 080    番地だけ。s[i] は書けない
  //     変数 p（unsigned char *）  中身: 080    同じ番地。p[i] は 080 + i の箱
  //
  //     番地    080   081   082   083   084
  //           +-----+-----+-----+-----+-----+
  //           | 'h' | 'e' | 'l' | 'l' | 'o' |   この箱の列は 1 つだけ。コピーされない
  //           +-----+-----+-----+-----+-----+
  //              ^ s も p も、ここを指す
  //
  //   コピーされるのは番地（8 バイトの数）だけ。p[0] に書けば、s が指す箱が変わる。
  //   C では void * から別の型のポインタへの代入にキャストは要らない。
  //
  // 2 行目: int の c（4 バイト）を、箱 1 つに入る 0〜255 の値 v にする。
  //   文字が 1 バイトの数であること、'A' が 4 バイトの int であることは docs/memory_basics.md の 1.5 節。
  //
  //     unsigned char v = (unsigned char)c;
  //     ~~~~~~~~~~~~~~~   ~~~~~~~~~~~~~~~^
  //     (a)               (b)            (c)
  //
  //     (a) 新しい変数 v を作る。型は unsigned char なので、v の箱は 1 バイト（0〜255）
  //     (b) キャスト（cast）。「(型)値」の形で、値をその型に変換する演算子
  //     (c) 変換する元の値。引数 c（int、4 バイト）
  //
  //   c の箱と v の箱は別の場所にある。c は変わらず、変換した値が v の箱に入る。
  //
  //     c（int、番地 030〜033）   | 41 | 01 | 00 | 00 |    c = 0x141 = 321 のとき
  //                                 |
  //                                 | (unsigned char) で 1 バイトの値にする
  //                                 v
  //     v（unsigned char）        | 41 |                   v = 0x41 = 65
  //
  //   キャストを書かずに unsigned char v = c; としても、代入のときに同じ規則で変換される。
  //   ここでは「4 バイトの値を 1 バイトに切り詰める」ことが読んで分かるように、キャストを書いている。
  //   変換の規則は「256 で割った余り」（C17 6.3.1.3）。この環境では c の一番小さい番地の 1 バイトと同じ値になる
  //   （リトルエンディアン）。examples/addresses.c を実際に動かした結果:
  //
  //     int c の値      c の 4 バイト（番地の小さい順）   (unsigned char)c
  //     'A' = 65        41  00  00  00                    65  = 0x41
  //     0x141 = 321     41  01  00  00                    65  = 0x41   上の 3 バイトは捨てる
  //     -1              ff  ff  ff  ff                    255 = 0xff
  //     256             00  01  00  00                    0   = 0x00
  //                     ^^ この 1 バイトが残る
  //
  //   箱に入れられるのは 1 バイトだけなので、標準の memset も「c を unsigned char に変換した値で埋める」と決めている。
  //   ft_memset(buf, 0x141, 3) は 'A' で埋める。
  unsigned char *p = s;
  unsigned char v = (unsigned char)c;
  for (size_t i = 0; i < n; i++) p[i] = v;
  return s;
}

void ft_bzero(void *s, size_t n) { ft_memset(s, 0, n); }

// @brief src から dst へ n バイトを前から順に写す。重なりは考えない（重なるなら memmove を使う）。
// n == 0 ならポインタを読まない（テストは NULL, NULL, 0 を渡す）。
//
// 例: memcpy(dst, src, 4)    src = 0a0 の "wxyz"、dst = 080 の "hello"
//
//   番地      0a0   0a1   0a2   0a3
//           +-----+-----+-----+-----+
//   src     | 'w' | 'x' | 'y' | 'z' |
//           +-----+-----+-----+-----+
//              |     |     |     |
//              v     v     v     v   i = 0, 1, 2, 3 の順に d[i] = s[i]
//           +-----+-----+-----+-----+-----+
//   dst 後  | 'w' | 'x' | 'y' | 'z' | 'o' |   084 の 'o' は範囲外なので残る
//           +-----+-----+-----+-----+-----+
//   番地      080   081   082   083   084
void *ft_memcpy(void *dst, const void *src, size_t n) {
  // ft_memset の 1 行目と同じ: 番地はそのままで、1 バイトずつの箱の列として見る。
  // const は「この番地を通しては書かない」という約束。読むだけの src に付ける。
  unsigned char *d = dst;
  const unsigned char *s = src;
  for (size_t i = 0; i < n; i++) d[i] = s[i];
  return dst;
}

// @brief 重なってもよいコピー。dst が src より後ろで重なるときだけ、後ろから写す。
// 位置の比較は uintptr_t で行う: 別々のオブジェクトを指すポインタどうしを < で比べるのは
// C では未定義動作なので、整数に変換して比べる（変換の結果は処理系定義だが、glibc・この環境では単純なアドレス）。
//
// 例: memmove(buf + 2, buf, 4)    buf = "abcdo"、src = 080、dst = 082、n = 4
//
//   番地        080   081   082   083   084   085
//             +-----+-----+-----+-----+
//   src       |  s0 |  s1 |  s2 |  s3 |
//             +-----+-----+-----+-----+
//                         +-----+-----+-----+-----+
//   dst                   |  d0 |  d1 |  d2 |  d3 |
//                         +-----+-----+-----+-----+
//                         ^^^^^^^^^^^
//                         082・083 は src と dst の両方に入る（重なり）
//
// 前から写すと壊れる（memcpy と同じ順）。[ ] はその回に書いた箱
//
//                080  081  082  083  084  085
//   最初          a    b    c    d    o    00
//   1: d0=s0      a    b   [a]   d    o    00   082 の c を上書き
//   2: d1=s1      a    b    a   [b]   o    00   083 の d を上書き
//   3: d2=s2      a    b    a    b   [a]   00   s2（082）はもう a。写したいのは c
//   4: d3=s3      a    b    a    b    a   [b]   結果 a b a b a b（誤り）
//
// 後ろから写すと正しい（i = n-1 から 0 へ）
//
//                080  081  082  083  084  085
//   最初          a    b    c    d    o    00
//   1: d3=s3      a    b    c    d    o   [d]
//   2: d2=s2      a    b    c    d   [c]   d
//   3: d1=s1      a    b    c   [b]   c    d   s3 は 1 回目に読み終えたので、083 を上書きしてよい
//   4: d0=s0      a    b   [a]   b    c    d   結果 a b a b c d（正しい。実行結果と同じ）
//
// dst が src より後ろで重なる（src < dst < src + n）→ 後ろから。それ以外 → 前から
// （dst が前にあるときは、前から写せば、書く箱をまだ読まない）。
void *ft_memmove(void *dst, const void *src, size_t n) {
  unsigned char *d = dst;
  const unsigned char *s = src;
  uintptr_t di = (uintptr_t)dst, si = (uintptr_t)src;
  if (d == s || n == 0) return dst;
  if (di > si && di < si + n) {
    for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];  // size_t は負にならないので i − 1 で添字を作る
  } else {
    for (size_t i = 0; i < n; i++) d[i] = s[i];
  }
  return dst;
}

// @brief s の先頭 n バイトから、(unsigned char)c と等しい最初のバイトを探す。なければ NULL。
//
// 例: memchr(buf, 'l', 5)    buf = "hello"、s = 080
//
//   番地      080   081   082   083   084
//           +-----+-----+-----+-----+-----+
//   中身    | 'h' | 'e' | 'l' | 'l' | 'o' |
//           +-----+-----+-----+-----+-----+
//   i          0     1     2
//   比較       x     x     =   i = 2 で見つかり、番地 082（&p[2]）を返す
//           083 の 'l' は見ない（最初の 1 つだけ）。'z' を探すと 5 つとも x で NULL
void *ft_memchr(const void *s, int c, size_t n) {
  // ft_memset の 2 行と同じ。比べる相手の p[i] は 0〜255 なので、c も 0〜255 に変換してから比べる。
  // 変換しないと、c = -1 のとき、0xff の箱（値 255）と -1 は等しくならず、見つからない。
  const unsigned char *p = s;
  unsigned char v = (unsigned char)c;
  for (size_t i = 0; i < n; i++)
    if (p[i] == v) return (void *)(uintptr_t)(p + i);  // 標準の memchr と同じく const を外す（uintptr_t を経由して警告を避ける）
  return NULL;
}

// @brief 先頭 n バイトを unsigned char として比べ、最初に違うバイトの差を返す。全部同じなら 0。
//
// 例: a = {0x61, 0x80}、b = {0x61, 0x7f}、n = 2
//
//   i              0           1
//   a[i]          0x61     0x80 = 128
//   b[i]          0x61     0x7f = 127
//   比較           同じ          違う   → 128 − 127 = 1（正: a のほうが大きい）
//
// 符号付きの char で読むと 0x80 は −128 になり、−128 − 127 = −255（負: 大小が逆）。
// 差は int に格上げしてから引くので、0x00 と 0xff の比較は −255 になる（unsigned char どうしの引き算でも負になれる）。
int ft_memcmp(const void *a, const void *b, size_t n) {
  const unsigned char *x = a, *y = b;
  for (size_t i = 0; i < n; i++)
    if (x[i] != y[i]) return (int)x[i] - (int)y[i];
  return 0;
}
