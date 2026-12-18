// 読む順番 2/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/ctype.c
//   次に読む: src/str.c
//   このファイルが使う: なし（ほかのファイルの関数を呼ばない）
//   このファイルを使う: str.c（ft_strdup が ft_memcpy）、conv.c（ft_calloc が ft_bzero）、gen.c（ft_substr・ft_strjoin が ft_memcpy）
//
// p01-libft: メモリの関数。契約は include/libft.h、仕様は SUBJECT.md。
// メモリ・番地・ポインタの前提は docs/memory_basics.md（図と実際の番地の表示）。
// 各関数の最初の `unsigned char *bytes = s;` と `unsigned char fill_byte = (unsigned char)c;` の形の行の意味は、ft_memset の中のコメント。
// 引数名（s・c・n・dst・src）は、ヘッダと man ページの名前に合わせている。中で作る変数には、何が入っているかの名前を付けている。
//
// どの関数も void * を unsigned char * として 1 バイトずつ扱う。
// unsigned char は値の表現にパディングビットがなく、どんなオブジェクトのバイトも読み書きしてよい型（C17 6.2.6.1）。
// 符号付きの char で比べると、0x80 以上のバイトが負の値になり、memcmp の符号が逆になる（SUBJECT.md の問い 3）。
//
// 図の番地は下 3 桁だけを書く（例: 080 は 0x...080）。memset・memchr・memmove の例は
// examples/addresses.c を実際に動かした結果と同じ番地、memcpy・memcmp の番地と値は説明用の例。
#include <stdint.h>

#include "libft.h"

void *ft_memset(void *s, int c, size_t n) {
  // s から n バイトを、c を unsigned char に変換した値で埋めて s を返す。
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
  //            bytes[0]〜bytes[n-1] の 3 バイトだけ書く。s + n（083）は範囲外

  // 次の 2 行は、メモリに書く前の準備（まだどの箱にも書かない）。ほかの関数の最初の行も同じ考え方。
  //
  // 1 行目: 同じ番地を「1 バイトずつの箱の列」として見るポインタ bytes を作る。
  //   s は void * なので、番地は持っているが、そこに何バイトの何があるかを知らない。s[i] も s + 1 も書けない。
  //   同じ番地を unsigned char * の bytes に入れると、bytes[i] は「番地 s + i の 1 バイトの箱（0〜255）」になる。
  //
  //     引数 s（void *）               中身: 080    番地だけ。s[i] は書けない
  //     変数 bytes（unsigned char *）  中身: 080    同じ番地。bytes[i] は 080 + i の箱
  //
  //     番地    080   081   082   083   084
  //           +-----+-----+-----+-----+-----+
  //           | 'h' | 'e' | 'l' | 'l' | 'o' |   この箱の列は 1 つだけ。コピーされない
  //           +-----+-----+-----+-----+-----+
  //              ^ s も bytes も、ここを指す
  //
  //   コピーされるのは番地（8 バイトの数）だけ。bytes[0] に書けば、s が指す箱が変わる。
  //   C では void * から別の型のポインタへの代入にキャストは要らない。
  //
  // 2 行目: int の c（4 バイト）を、箱 1 つに入る 0〜255 の値 fill_byte（埋める 1 バイトの値）にする。
  //   文字が 1 バイトの数であること、'A' が 4 バイトの int であることは docs/memory_basics.md の 1.5 節。
  //
  //     unsigned char fill_byte = (unsigned char)c;
  //     ~~~~~~~~~~~~~~~~~~~~~~~   ~~~~~~~~~~~~~~~^
  //     (a)                       (b)            (c)
  //
  //     (a) 新しい変数 fill_byte を作る。型は unsigned char なので、fill_byte の箱は 1 バイト（0〜255）
  //     (b) キャスト（cast）。「(型)値」の形で、値をその型に変換する演算子
  //     (c) 変換する元の値。引数 c（int、4 バイト）
  //
  //   c の箱と fill_byte の箱は別の場所にある。c は変わらず、変換した値が fill_byte の箱に入る。
  //
  //     c（int、番地 030〜033）     | 41 | 01 | 00 | 00 |    c = 0x141 = 321 のとき
  //                                   |
  //                                   | (unsigned char) で 1 バイトの値にする
  //                                   v
  //     fill_byte（unsigned char）  | 41 |                   fill_byte = 0x41 = 65
  //
  //   キャストを書かずに unsigned char fill_byte = c; としても、代入のときに同じ規則で変換される。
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
  unsigned char *bytes = s;
  unsigned char fill_byte = (unsigned char)c;
  for (size_t i = 0; i < n; i++) bytes[i] = fill_byte;
  return s;
}

void ft_bzero(void *s, size_t n) { ft_memset(s, 0, n); }

void *ft_memcpy(void *dst, const void *src, size_t n) {
  // src から dst へ n バイトを前から順に写す。重なりは考えない（重なるなら memmove を使う）。
  // n == 0 ならポインタを読まない（テストは NULL, NULL, 0 を渡す）。
  //
  // 例: memcpy(dst, src, 4)    src = 0a0 の "wxyz"、dst = 080 の "hello"
  //
  //   番地      0a0   0a1   0a2   0a3
  //           +-----+-----+-----+-----+
  //   src     | 'w' | 'x' | 'y' | 'z' |
  //           +-----+-----+-----+-----+
  //              |     |     |     |
  //              v     v     v     v   i = 0, 1, 2, 3 の順に dst_bytes[i] = src_bytes[i]
  //           +-----+-----+-----+-----+-----+
  //   dst 後  | 'w' | 'x' | 'y' | 'z' | 'o' |   084 の 'o' は範囲外なので残る
  //           +-----+-----+-----+-----+-----+
  //   番地      080   081   082   083   084

  // ft_memset の 1 行目と同じ: 番地はそのままで、1 バイトずつの箱の列として見る。
  // const は「この番地を通しては書かない」という約束。読むだけの src に付ける。
  unsigned char *dst_bytes = dst;
  const unsigned char *src_bytes = src;
  for (size_t i = 0; i < n; i++) dst_bytes[i] = src_bytes[i];
  return dst;
}

void *ft_memmove(void *dst, const void *src, size_t n) {
  // 重なってもよいコピー。dst が src より後ろで重なるときだけ、後ろから写す。
  // 位置の比較は uintptr_t で行う: 別々のオブジェクトを指すポインタどうしを < で比べるのは
  // C では未定義動作なので、整数に変換して比べる（変換の結果は処理系定義だが、glibc・この環境では単純なアドレス）。
  //
  // 例: memmove(buf + 2, buf, 4)    buf = "abcdo"、src = 080、dst = 082、n = 4
  //
  //   番地        080   081   082   083   084   085
  //             +-----+-----+-----+-----+
  //   src       |src0 |src1 |src2 |src3 |
  //             +-----+-----+-----+-----+
  //                         +-----+-----+-----+-----+
  //   dst                   |dst0 |dst1 |dst2 |dst3 |
  //                         +-----+-----+-----+-----+
  //                         ^^^^^^^^^^^
  //                         082・083 は src と dst の両方に入る（重なり）
  //
  // 前から写すと壊れる（memcpy と同じ順）。[ ] はその回に書いた箱。src[k] は src_bytes[k]、dst[k] は dst_bytes[k] の略
  //
  //                          080  081  082  083  084  085
  //   最初                    a    b    c    d    o    00
  //   1: dst[0] = src[0]      a    b   [a]   d    o    00   082 の c を上書き
  //   2: dst[1] = src[1]      a    b    a   [b]   o    00   083 の d を上書き
  //   3: dst[2] = src[2]      a    b    a    b   [a]   00   src[2]（082）はもう a。写したいのは c
  //   4: dst[3] = src[3]      a    b    a    b    a   [b]   結果 a b a b a b（誤り）
  //
  // 後ろから写すと正しい（i = n-1 から 0 へ）
  //
  //                          080  081  082  083  084  085
  //   最初                    a    b    c    d    o    00
  //   1: dst[3] = src[3]      a    b    c    d    o   [d]
  //   2: dst[2] = src[2]      a    b    c    d   [c]   d
  //   3: dst[1] = src[1]      a    b    c   [b]   c    d   src[3] は 1 回目に読み終えたので、083 を上書きしてよい
  //   4: dst[0] = src[0]      a    b   [a]   b    c    d   結果 a b a b c d（正しい。実行結果と同じ）
  //
  // dst が src より後ろで重なる（src < dst < src + n）→ 後ろから。それ以外 → 前から
  // （dst が前にあるときは、前から写せば、書く箱をまだ読まない）。
  unsigned char *dst_bytes = dst;
  const unsigned char *src_bytes = src;
  uintptr_t dst_addr = (uintptr_t)dst, src_addr = (uintptr_t)src;  // 番地を整数として比べるため
  if (dst_addr == src_addr || n == 0) return dst;
  if (dst_addr > src_addr && dst_addr < src_addr + n) {
    for (size_t i = n; i > 0; i--) dst_bytes[i - 1] = src_bytes[i - 1];  // size_t は負にならないので i − 1 で添字を作る
  } else {
    for (size_t i = 0; i < n; i++) dst_bytes[i] = src_bytes[i];
  }
  return dst;
}

void *ft_memchr(const void *s, int c, size_t n) {
  // s の先頭 n バイトから、(unsigned char)c と等しい最初のバイトを探す。なければ NULL。
  //
  // 例: memchr(buf, 'l', 5)    buf = "hello"、s = 080
  //
  //   番地      080   081   082   083   084
  //           +-----+-----+-----+-----+-----+
  //   中身    | 'h' | 'e' | 'l' | 'l' | 'o' |
  //           +-----+-----+-----+-----+-----+
  //   i          0     1     2
  //   比較       x     x     =   i = 2 で見つかり、番地 082（&bytes[2]）を返す
  //           083 の 'l' は見ない（最初の 1 つだけ）。'z' を探すと 5 つとも x で NULL

  // ft_memset の 2 行と同じ。比べる相手の bytes[i] は 0〜255 なので、c も 0〜255 の target_byte（探す 1 バイトの値）に変換してから比べる。
  // 変換しないと、c = -1 のとき、0xff の箱（値 255）と -1 は等しくならず、見つからない。
  const unsigned char *bytes = s;
  unsigned char target_byte = (unsigned char)c;
  for (size_t i = 0; i < n; i++)
    if (bytes[i] == target_byte) return (void *)(uintptr_t)(bytes + i);  // 標準の memchr と同じく const を外す（uintptr_t を経由して警告を避ける）
  return NULL;
}

int ft_memcmp(const void *a, const void *b, size_t n) {
  // 先頭 n バイトを unsigned char として比べ、最初に違うバイトの差を返す。全部同じなら 0。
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
  const unsigned char *a_bytes = a, *b_bytes = b;
  for (size_t i = 0; i < n; i++)
    if (a_bytes[i] != b_bytes[i]) return (int)a_bytes[i] - (int)b_bytes[i];
  return 0;
}
