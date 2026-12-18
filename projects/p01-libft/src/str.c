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

  // len の箱を作って 0 を入れる。len は「次に見る箱の番号」と「ここまで数えた文字数」を兼ねる。
  //   s     | 'h' | 'i' | '!' |  00 |
  //   len      0                       ← s[0] から見始める
  size_t len = 0;

  // s[len] の箱を読み、00 でなければ len を 1 増やして次の箱へ。00 なら止まる。
  //   len = 0   s[0] = 'h'  00 でない → len = 1
  //   len = 1   s[1] = 'i'  00 でない → len = 2
  //   len = 2   s[2] = '!'  00 でない → len = 3
  //   len = 3   s[3] = 00              → 止まる
  while (s[len] != '\0') len++;

  // 止まったときの len は、00 の箱の番号 = 00 の前の文字数。3 を返す。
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

  // src の長さを数える（00 の前まで）。src = "hello" → src_len = 5。dst にはまだ何も書かない。
  size_t src_len = ft_strlen(src);

  // size == 0 なら dst には 1 箱も書けないので、何もしない。
  // 先に確かめるのは、size == 0 で size - 1 を計算すると SIZE_MAX に回り込むため（冒頭の size_t の説明）。
  if (size > 0) {
    // 写せる文字数を決める。最後の 1 箱は 00 に使うので、最大 size - 1 = 3。src が短ければ src_len。
    //   src_len = 5、size - 1 = 3 → 小さいほうの 3
    size_t copy_len = (src_len < size - 1) ? src_len : size - 1;

    // i = 0, 1, 2 の順に、src の箱の中身を dst の同じ番号の箱へ写す。
    //   i         0     1     2     3
    //   src      'h'   'e'   'l'   'l'   'o'   00
    //   dst      'h'   'e'   'l'    ?               ← i = 3 は copy_len なので写さない
    for (size_t i = 0; i < copy_len; i++) dst[i] = src[i];

    // 写した文字の次の箱（dst[3]）に 00 を書いて、文字列を終わらせる。
    //   dst     | 'h' | 'e' | 'l' |  00 |
    dst[copy_len] = '\0';
  }

  // 写した数（3）ではなく、src の長さ（5）を返す。5 >= size（4）なので、呼び出し側は切り詰めが起きたと分かる。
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

  // dst の今の長さを数える。ただし size 個の箱の外は読まない（dst の箱は size 個しかないため）。
  //   dst       | 'a' | 'b' |  00 |  ?  |  ?  |  ?  |
  //   dst_len      0     1     2                       ← dst[2] が 00 なので dst_len = 2 で止まる
  size_t dst_len = 0;
  while (dst_len < size && dst[dst_len] != '\0') dst_len++;

  // src の長さを数える。src = "cdefg" → src_len = 5
  size_t src_len = ft_strlen(src);

  // size 個の箱の中に 00 がなかった（dst_len が size まで進んだ）なら、つなげる場所がない。
  // dst を変えずに、作ろうとした長さ size + src_len を返す。この例では 2 != 6 なので先へ進む。
  if (dst_len == size) return size + src_len;

  // i は src の何文字目を写すか。写す先は dst[dst_len + i]（dst の 00 の箱から後ろ）。
  size_t i = 0;

  // src が終わるか、dst の箱が「00 の分の 1 箱」だけ残るまで、1 文字ずつ写す。
  //   i = 0   dst_len + i = 2 < 5   dst[2] = 'c'
  //   i = 1   dst_len + i = 3 < 5   dst[3] = 'd'
  //   i = 2   dst_len + i = 4 < 5   dst[4] = 'e'
  //   i = 3   dst_len + i = 5       5 < 5 でないので止まる（'f' 'g' は写さない）
  while (src[i] != '\0' && dst_len + i < size - 1) {
    dst[dst_len + i] = src[i];
    i++;
  }

  // 写した文字の次の箱（dst[5]）に 00 を書く。
  //   dst       | 'a' | 'b' | 'c' | 'd' | 'e' |  00 |
  dst[dst_len + i] = '\0';

  // 作ろうとした長さ 2 + 5 = 7 を返す。7 >= 6 なので、呼び出し側は切り詰めが起きたと分かる。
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

  // 探す文字を char にする。s の箱は char なので、同じ型どうしで比べる。
  //   c = 'c'（int、4 バイト） → target = 'c'（char、1 バイト）
  char target = (char)c;

  // i = 0 から 1 箱ずつ見る。for の条件が空なのは、終わりは中の 2 つの return で決まるため。
  //   例 ft_strchr("abca", 'c')
  //   i = 0   s[0] = 'a'   違う。00 でもない → 次へ
  //   i = 1   s[1] = 'b'   違う。00 でもない → 次へ
  //   i = 2   s[2] = 'c'   一致 → 番地 s + 2 を返す
  for (size_t i = 0;; i++) {
    // 一致したら、その箱の番地を返す。s は const（書かない約束）だが、戻り値の型は char * なので const を外す
    // （標準の strchr と同じ。uintptr_t を経由して、const を外す警告を避ける）。
    // target が '\0' のときは、終わりの 00 の箱でここに当たる → s + 4 を返す。そのため 00 の判定より先に置く。
    if (s[i] == target) return (char *)(uintptr_t)(s + i);

    // 00 まで来ても見つからなければ NULL（番地 0。「どこも指さない」の印）。
    if (s[i] == '\0') return NULL;
  }
}

char *ft_strrchr(const char *s, int c) {
  // ft_strchr の最後に見つかる版。上の例で 'a' なら番地 s + 3 を返す。
  // 前から最後まで見て、見つかるたびに覚え直す（長さを先に数えて後ろから探す方法もある）。

  // 探す文字を char にする（ft_strchr と同じ）。
  char target = (char)c;

  // 最後に見つかった箱の番地を覚えておく箱。まだ見つかっていないので NULL。
  const char *last_found = NULL;

  // 最後の 00 まで全部見て、見つかるたびに last_found を書き換える。
  //   例 ft_strrchr("abca", 'a')
  //   i = 0   s[0] = 'a'   一致 → last_found = s + 0
  //   i = 1   s[1] = 'b'
  //   i = 2   s[2] = 'c'
  //   i = 3   s[3] = 'a'   一致 → last_found = s + 3（前の s + 0 は上書きされる）
  //   i = 4   s[4] = 00    終わり → s + 3 を返す
  for (size_t i = 0;; i++) {
    if (s[i] == target) last_found = s + i;

    // 00 に着いたら、覚えている番地を返す。1 度も見つからなければ NULL のまま返る。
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

  // i = 0 から n - 1 まで、同じ番号の箱どうしを比べる。
  for (size_t i = 0; i < n; i++) {
    // それぞれの箱の中身を 0〜255 の値として取り出す（mem.c の memcmp と同じ理由）。
    //   i = 2   a[2] = 'c' → a_byte = 99、b[2] = 'd' → b_byte = 100
    unsigned char a_byte = (unsigned char)a[i], b_byte = (unsigned char)b[i];

    // 違ったら差を返す。99 − 100 = −1（負: a のほうが小さい）。
    // unsigned char どうしの引き算は、int に格上げしてから計算されるので負になれる。
    if (a_byte != b_byte) return a_byte - b_byte;

    // ここに来たのは a_byte == b_byte のとき。それが 00 なら、両方の文字列が同時に終わった → 等しい。
    // この判定がないと、00 の後ろの箱（文字列の外）まで比べてしまう。
    if (a_byte == '\0') return 0;
  }

  // n 文字すべて同じだった。ft_strncmp("abc", "abd", 2) は i = 0, 1 だけ比べてここに来る → 0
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

  // 以下の行ごとの例: hay = "aaab"、needle = "aab"、len = 4
  //
  // needle の長さを数える。"aab" → needle_len = 3
  size_t needle_len = ft_strlen(needle);

  // 空の needle は、どこにでも（先頭に）入っているとみなして hay を返す（BSD の strnstr と同じ）。
  if (needle_len == 0) return (char *)(uintptr_t)hay;

  // i は「needle の先頭を hay のどこに当てるか」。len の範囲の中で、hay が終わるまで 1 つずつずらす。
  for (size_t i = 0; i < len && hay[i] != '\0'; i++) {
    // i から len までに残っている箱の数は len − i。needle がそれより長ければ、この先どこにも収まらない。
    //   i = 0   残り 4 >= 3 → 続ける
    //   i = 1   残り 3 >= 3 → 続ける
    if (needle_len > len - i) return NULL;

    // i から何文字一致したかを数える箱。
    size_t matched = 0;

    // hay[i + matched] と needle[matched] を、違うか needle の最後まで比べる。
    //   i = 0   hay[0..]    a a a b
    //           needle      a a b
    //           matched = 0: 'a' = 'a'、1: 'a' = 'a'、2: 'a' と 'b' が違う → matched = 2 で止まる
    //   i = 1   hay[1..]    a a b
    //           needle      a a b      → 3 文字とも同じ、matched = 3
    while (matched < needle_len && hay[i + matched] == needle[matched]) matched++;

    // needle の全部が一致したら、当てた位置の番地 hay + i を返す。i = 1 → hay + 1
    // 一致しなかったら for に戻り、i を 1 だけずらして最初から比べ直す（失敗した位置まで飛ばない）。
    if (matched == needle_len) return (char *)(uintptr_t)(hay + i);
  }

  // len の範囲の中にも、hay の中にも見つからなかった。
  return NULL;
}

char *ft_strdup(const char *s) {
  // s を malloc した新しい箱の列に写して返す。箱は strlen(s) + 1 個（00 の分）。
  // 戻り値の持ち主は呼び出し側で、free する責任も呼び出し側に移る。malloc が失敗したら NULL。
  //
  //   s            番地 080   | 'h' | 'i' |  00 |
  //   戻り値        番地 2a0   | 'h' | 'i' |  00 |    ← malloc で新しく確保した、別の 3 個の箱

  // 必要な箱の数 = 文字数 + 00 の 1 箱。s = "hi" → 2 + 1 = 3
  size_t size = ft_strlen(s) + 1;

  // malloc に 3 バイトの箱を頼む。返ってくるのは、新しく確保された箱の列の先頭の番地（例: 2a0）。
  //   copy（番地 2a0）  |  ?  |  ?  |  ?  |    ← 中身はまだ決まっていない
  // malloc はここで OS やヒープの管理（01-7）に処理を頼み、確保できなければ NULL を返す。
  char *copy = malloc(size);

  // 確保できなかったら NULL を返す。copy の箱に何も書いてはいけない（番地 0 は書けない場所）。
  if (copy == NULL) return NULL;

  // s の 3 バイト（00 も含む）を、新しい箱へ写す。
  //   s     （番地 080）  | 'h' | 'i' |  00 |
  //   copy  （番地 2a0）  | 'h' | 'i' |  00 |    ← 中身は同じ、場所は別
  ft_memcpy(copy, s, size);

  // 新しい箱の番地を返す。この箱を free するのは呼び出し側の責任になる。
  return copy;
}
