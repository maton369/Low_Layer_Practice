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

  // 以下の行ごとの例: memset(buf, 'A', 3)、bytes = 080、fill_byte = 0x41

  // i = 0 から n − 1 まで、bytes[i]（番地 080 + i の箱）に fill_byte を書く。
  //   i = 0   080 の箱 'h' → 'A'
  //   i = 1   081 の箱 'e' → 'A'
  //   i = 2   082 の箱 'l' → 'A'
  //   i = 3   3 < 3 でない → 止まる（083 には書かない）
  for (size_t i = 0; i < n; i++) bytes[i] = fill_byte;

  // 受け取った番地 s（080）をそのまま返す（標準の memset と同じ契約。呼び出しをつなげて書けるように）。
  return s;
}

void ft_bzero(void *s, size_t n) {
  // s から n バイトを 0 にする。0 で埋める memset と同じなので、ft_memset を呼ぶ。
  //   前   | 'h' | 'e' | 'l' |       ft_bzero(buf, 3)
  //   後   |  00 |  00 |  00 |
  ft_memset(s, 0, n);
}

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

  // 以下の行ごとの例: memcpy(dst, src, 4)、src = 0a0 の "wxyz"、dst = 080 の "hello"

  // i = 0 から n − 1 まで、src の箱を 1 つ読んで、dst の同じ番号の箱に書く。
  //   i = 0   0a0 の 'w' を読む → 080 に書く
  //   i = 1   0a1 の 'x' を読む → 081 に書く
  //   i = 2   0a2 の 'y' を読む → 082 に書く
  //   i = 3   0a3 の 'z' を読む → 083 に書く
  //   i = 4   止まる（084 の 'o' はそのまま）
  // n == 0 なら 1 回も回らないので、src・dst が NULL でも箱を読み書きしない。
  for (size_t i = 0; i < n; i++) dst_bytes[i] = src_bytes[i];

  // dst の番地（080）を返す。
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
  // 以下の行ごとの例: memmove(buf + 2, buf, 4)、src = 080、dst = 082、n = 4

  // 2 つの番地を、1 バイトずつの箱の列として見る（ft_memset の 1 行目と同じ）。
  unsigned char *dst_bytes = dst;
  const unsigned char *src_bytes = src;

  // 番地を整数（uintptr_t: 番地を入れられる大きさの符号なし整数）に変換する。
  // 別々の配列を指すかもしれない 2 つのポインタを < で比べるのは C では未定義動作なので、整数どうしで比べる。
  //   dst_addr = 0x...082、src_addr = 0x...080
  uintptr_t dst_addr = (uintptr_t)dst, src_addr = (uintptr_t)src;

  // 同じ場所へのコピーか、0 バイトなら、何もしなくてよい。
  if (dst_addr == src_addr || n == 0) return dst;

  // dst が src より後ろにあり、かつ src の範囲（080〜083）の中から始まるか。
  //   082 > 080 かつ 082 < 080 + 4 = 084 → 真（後ろで重なる）→ 後ろから写す
  if (dst_addr > src_addr && dst_addr < src_addr + n) {
    // i = n から 1 まで数え、i − 1 番目の箱を写す。i >= 0 で止めないのは、size_t の i は 0 から 1 を引くと
    // いちばん大きい値に回り込み、i >= 0 が常に真になるため（str.c の size_t の説明）。
    //   i = 4   src[3]（083 の 'd'）→ dst[3]（085）
    //   i = 3   src[2]（082 の 'c'）→ dst[2]（084）
    //   i = 2   src[1]（081 の 'b'）→ dst[1]（083）   083 の 'd' は i = 4 で読み終えている
    //   i = 1   src[0]（080 の 'a'）→ dst[0]（082）   082 の 'c' は i = 3 で読み終えている
    //   i = 0   止まる → 080〜085 は a b a b c d
    for (size_t i = n; i > 0; i--) dst_bytes[i - 1] = src_bytes[i - 1];
  } else {
    // 重ならないか、dst が前にある。前から写しても、まだ読んでいない src の箱を先に書き換えることはない。
    //   例 memmove(buf, buf + 2, 4)（dst = 080、src = 082）: 080 に 082 を写す時点で、082 はまだ読む前の値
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

  // 以下の行ごとの例: memchr(buf, 'l', 5)、bytes = 080、target_byte = 0x6c（'l'）

  // i = 0 から n − 1 まで、箱の中身と target_byte を比べる。
  //   i = 0   080 の 'h'   違う
  //   i = 1   081 の 'e'   違う
  //   i = 2   082 の 'l'   同じ → 番地 080 + 2 = 082 を返す
  for (size_t i = 0; i < n; i++)
    // 見つかった箱の番地（bytes + i）を返す。s は const（書かない約束）だが、戻り値の型は void * なので
    // const を外す（標準の memchr と同じ契約。uintptr_t を経由して、const を外す警告を避ける）。
    if (bytes[i] == target_byte) return (void *)(uintptr_t)(bytes + i);

  // n バイトの中になかった（'z' を探したとき）。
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
  // 以下の行ごとの例: a = {0x61, 0x80}、b = {0x61, 0x7f}、n = 2

  // 2 つの番地を、1 バイトずつ 0〜255 として読む箱の列として見る。
  const unsigned char *a_bytes = a, *b_bytes = b;

  // 同じ番号の箱どうしを比べ、最初に違ったところで差を返す。
  //   i = 0   0x61 と 0x61   同じ → 次へ
  //   i = 1   0x80 と 0x7f   違う → 128 − 127 = 1 を返す（正: a のほうが大きい）
  for (size_t i = 0; i < n; i++)
    // int にしてから引く。unsigned char のままでも計算は int に格上げされるが、書いて分かるようにしている。
    if (a_bytes[i] != b_bytes[i]) return (int)a_bytes[i] - (int)b_bytes[i];

  // n バイトすべて同じ。
  return 0;
}
