// 読む順番 5/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/conv.c
//   次に読む: src/put.c
//   このファイルが使う: str.c の ft_strlen・ft_strdup・ft_strchr、mem.c の ft_memcpy
//   このファイルを使う: なし（ライブラリの中では呼ばれない。後の課題では p07-pipex が ft_split を使う）
//
// p01-libft: 新しい文字列を作る関数。契約は include/libft.h、仕様は SUBJECT.md。
//
// どの関数も、malloc で新しい箱の列を確保して返す。元の文字列は変えない（ft_striteri だけは例外）。
// 返した箱の持ち主は呼び出し側で、使い終わったら free する。malloc が失敗したら NULL を返す。
#include <stdlib.h>

#include "libft.h"

char *ft_substr(const char *s, unsigned int start, size_t len) {
  // s[start] から最大 len 文字を写した新しい文字列。start が strlen(s) 以上なら ""。
  //
  // 例: ft_substr("hello", 1, 3) → "ell"、ft_substr("hello", 3, 100) → "lo"（残りは 2 文字しかない）
  //
  //   i         0     1     2     3     4     5
  //   s        'h'   'e'   'l'   'l'   'o'    00
  //                  ^start <- len = 3 ->
  //   戻り値   | 'e' | 'l' | 'l' |  00 |       新しく確保した 4 箱
  //
  // 箱の数は min(len, 残りの文字数) + 1。len をそのまま使うと、100 + 1 箱のように余分に確保する。

  // 以下の行ごとの例: ft_substr("hello", 3, 100)

  // s の長さ。"hello" → 5
  size_t s_len = ft_strlen(s);

  // start が文字列の外（5 以上）なら、空の文字列を新しく作って返す（NULL ではなく ""）。3 < 5 なので先へ。
  if (start >= s_len) return ft_strdup("");

  // start から後ろに残っている文字数。5 − 3 = 2（'l' 'o'）
  size_t copy_len = s_len - start;

  // len のほうが短ければ len 文字だけにする。len = 100 は 2 より長いので、2 のまま。
  if (len < copy_len) copy_len = len;

  // 2 文字 + 00 の 1 箱 = 3 バイトを確保する。
  //   sub（例: 番地 2a0）  |  ?  |  ?  |  ?  |
  char *sub = malloc(copy_len + 1);

  // 確保できなければ NULL。
  if (sub == NULL) return NULL;

  // s + 3（'l' の箱の番地）から 2 バイトを写す。
  //   s      | 'h' | 'e' | 'l' | 'l' | 'o' |  00 |
  //                        ^ s + 3
  //   sub    | 'l' | 'o' |  ?  |
  ft_memcpy(sub, s + start, copy_len);

  // 最後の箱に 00 を書く。
  //   sub    | 'l' | 'o' |  00 |
  sub[copy_len] = '\0';

  return sub;
}

char *ft_strjoin(const char *a, const char *b) {
  // a と b を続けた新しい文字列。箱は strlen(a) + strlen(b) + 1 個。
  //
  //   a        | 'f' | 'o' | 'o' |  00 |
  //   b        | 'b' | 'a' | 'r' |  00 |
  //   戻り値   | 'f' | 'o' | 'o' | 'b' | 'a' | 'r' |  00 |
  //              <-- a の 3 文字 --> <-- b の 3 文字 -->  a の 00 は写さない

  // 以下の行ごとの例: a = "foo"、b = "bar"

  // 2 つの長さ。3 と 3
  size_t a_len = ft_strlen(a), b_len = ft_strlen(b);

  // 3 + 3 + 00 の 1 箱 = 7 バイトを確保する。
  //   joined  |  ?  |  ?  |  ?  |  ?  |  ?  |  ?  |  ?  |
  char *joined = malloc(a_len + b_len + 1);

  if (joined == NULL) return NULL;

  // 先頭から a の 3 文字を写す（a の 00 は写さない）。
  //   joined  | 'f' | 'o' | 'o' |  ?  |  ?  |  ?  |  ?  |
  ft_memcpy(joined, a, a_len);

  // joined + 3（4 つ目の箱）から、b の 3 文字と 00 の 4 バイトを写す。
  //   joined  | 'f' | 'o' | 'o' | 'b' | 'a' | 'r' |  00 |
  //                               ^ joined + a_len
  ft_memcpy(joined + a_len, b, b_len + 1);

  return joined;
}

char *ft_strtrim(const char *s, const char *set) {
  // s の両端から、set に含まれる文字を取り除いた新しい文字列。
  //
  // 例: ft_strtrim("  xx hi xx  ", " x") → "hi"
  //
  //   i         0  1  2  3  4  5  6  7  8  9  10 11
  //   s         _  _  x  x  _  h  i  _  x  x  _  _      （_ は空白）
  //   前から    >  >  >  >  >  ^ begin = 5              set の文字なら進む
  //   後ろから                    ^ end = 7  <  <  <  <  <  set の文字なら戻る（end は残す範囲の 1 つ後ろ）
  //   残す範囲  s[5]〜s[6] の "hi"。ft_substr(s, begin, end − begin) で作る
  //
  // 全部が set の文字なら、begin が末尾まで進んで end と同じになり、"" を返す（例: "xxxx" と "x"）。

  // 残す範囲の始まり（begin）と、終わりの 1 つ後ろ（end）。最初は文字列全体（0 と 12）。
  size_t begin = 0, end = ft_strlen(s);

  // 前から、set に含まれる文字の間 begin を進める。ft_strchr(set, 文字) は set の中にその文字があれば NULL 以外。
  //   begin = 0〜4   ' ' ' ' 'x' 'x' ' '   どれも set にある → 進む
  //   begin = 5      'h'                    set にない → 止まる
  // s[begin] が 00 かを先に見るのは、ft_strchr が 00 を「set の終わりの 00」として見つけてしまうため。
  while (s[begin] != '\0' && ft_strchr(set, s[begin]) != NULL) begin++;

  // 後ろから、set に含まれる文字の間 end を戻す。見るのは end の 1 つ前の箱（s[end − 1]）。
  //   end = 12〜8   s[11]〜s[7] は ' ' ' ' 'x' 'x' ' '   set にある → 戻る
  //   end = 7       s[6] = 'i'                          set にない → 止まる
  // end > begin の条件で、begin より前には戻らない（全部が set の文字のとき end = begin で止まる）。
  while (end > begin && ft_strchr(set, s[end - 1]) != NULL) end--;

  // begin から end − begin = 2 文字を新しい文字列にする → "hi"
  return ft_substr(s, (unsigned int)begin, end - begin);
}

static size_t count_words(const char *s, char c) {
  // 区切り文字 c で分けた、空でない部分（語）の数。語の始まりは「c でない文字で、前が c か先頭」。

  // 以下の行ごとの例: s = "  a b  cc "、c = ' '

  // 見つけた語の数。
  size_t count = 0;

  // 全部の箱を見て、語の始まりの箱だけを数える。
  //   i = 2   'a'   前の s[1] が ' ' → 始まり、count = 1
  //   i = 4   'b'   前が ' ' → 始まり、count = 2
  //   i = 7   'c'   前が ' ' → 始まり、count = 3
  //   i = 8   'c'   前が 'c' → 語の途中なので数えない
  // i == 0 を先に調べるのは、i = 0 のとき s[i − 1]（s の前の箱）を読まないため。
  for (size_t i = 0; s[i] != '\0'; i++)
    if (s[i] != c && (i == 0 || s[i - 1] == c)) count++;

  return count;
}

static char **free_words(char **words, size_t count) {
  // ft_split の途中で失敗したとき、確保済みの words[0]〜words[count-1] と words 自体を解放する。

  // 以下の行ごとの例: 3 語目の確保に失敗した（count = 2）
  //   words  | "a" の番地 | "b" の番地 |  ?  |  ?  |

  // 作り終えた語を後ろから free する。words[--count] は count を 1 減らしてからその要素を読む。
  //   count = 2 → free(words[1])（"b"）、count = 1 → free(words[0])（"a"）、count = 0 → 止まる
  while (count > 0) free(words[--count]);

  // 番地の配列そのものを free する。順番を逆にすると、free した配列から語の番地を読むことになる。
  free(words);

  // 呼び出し元が「return free_words(...)」と書けるよう、NULL を返す。
  return NULL;
}

char **ft_split(const char *s, char c) {
  // s を c で区切った、空でない部分の配列。配列の最後の要素は NULL。
  //
  // 例: ft_split("  a b  cc ", ' ')
  //
  //   i         0  1  2  3  4  5  6  7  8  9
  //   s         _  _  a  _  b  _  _  c  c  _      （_ は空白）
  //   語              1     2        3--3          → 3 語。配列は 3 + 1 要素（最後の NULL の分）
  //
  // 戻り値は「番地の配列」。各要素は、別々に malloc した語の箱を指す。
  //
  //   words --> +------+------+------+------+
  //             |  *   |  *   |  *   | NULL |     char * が 4 つ並んだ箱（1 つ 8 バイト）
  //             +--|---+--|---+--|---+------+
  //                v      v      v
  //              "a"00  "b"00  "cc"00              それぞれ別の malloc
  //
  // 呼び出し側は words[0]、words[1]、words[2] と words 自体を free する。
  // 途中の malloc が失敗したら、それまでに確保した語と words を解放して NULL を返す（作りかけを残さない）。

  // 語の数を先に数える。"  a b  cc " → 3
  size_t word_count = count_words(s, c);

  // 番地の箱を 3 + 1 個（最後の NULL の分）確保する。char * は 8 バイトなので 4 × 8 = 32 バイト。
  //   words  |  ?  |  ?  |  ?  |  ?  |
  char **words = malloc((word_count + 1) * sizeof *words);

  if (words == NULL) return NULL;

  // done: 作り終えた語の数（= 次に書く words の番号）。pos: s の中で次に読む箱の番号。
  size_t done = 0, pos = 0;

  // 語を 1 つずつ作る。
  //   done = 0   区切りを飛ばして pos = 2、語は s[2]〜s[2]、pos = 3 で止まる → words[0] = "a"
  //   done = 1   pos = 4、語は s[4]、pos = 5 → words[1] = "b"
  //   done = 2   pos = 7、語は s[7]〜s[8]、pos = 9 → words[2] = "cc"
  while (done < word_count) {
    // 区切りの文字を飛ばして、語の先頭へ。
    while (s[pos] == c) pos++;

    // 語の先頭の番号を覚える。
    size_t word_start = pos;

    // 語の終わり（区切りか 00）まで進む。pos は語の 1 つ後ろで止まる。
    while (s[pos] != '\0' && s[pos] != c) pos++;

    // 語の部分（pos − word_start 文字）を新しい文字列にし、その番地を words[done] に入れる。
    //   words  | "a" の番地 |  ?  |  ?  |  ?  |
    words[done] = ft_substr(s, (unsigned int)word_start, pos - word_start);

    // 確保に失敗したら、作り終えた done 個の語と words を解放して NULL を返す。
    if (words[done] == NULL) return free_words(words, done);

    done++;
  }

  // 最後の箱に NULL を入れて、配列の終わりの印にする。
  //   words  | "a" の番地 | "b" の番地 | "cc" の番地 | NULL |
  words[done] = NULL;

  return words;
}

char *ft_strmapi(const char *s, char (*f)(unsigned int, char)) {
  // s の各文字に f(番号, 文字) を当てた結果を並べた新しい文字列。s は変えない。
  //
  // 例: f が奇数番目を大文字にする関数のとき、ft_strmapi("abcd", f) → "aBcD"
  //
  //   i         0     1     2     3
  //   s        'a'   'b'   'c'   'd'
  //   f(i, s[i]) 'a'  'B'   'c'   'D'    → 新しい箱に入れる

  // s の長さ。"abcd" → 4
  size_t len = ft_strlen(s);

  // 4 + 1 バイトの新しい箱。
  char *mapped = malloc(len + 1);

  if (mapped == NULL) return NULL;

  // 各文字に f を当てた結果を、新しい箱の同じ番号に入れる。s は変えない。
  // f は関数の番地（関数ポインタ）。f(...) と書くと、その番地の関数を呼ぶ。
  //   i = 0   f(0, 'a') = 'a'   mapped[0] = 'a'
  //   i = 1   f(1, 'b') = 'B'   mapped[1] = 'B'
  //   i = 2   f(2, 'c') = 'c'   mapped[2] = 'c'
  //   i = 3   f(3, 'd') = 'D'   mapped[3] = 'D'
  for (size_t i = 0; i < len; i++) mapped[i] = f((unsigned int)i, s[i]);

  // 最後に 00。mapped = "aBcD"
  mapped[len] = '\0';

  return mapped;
}

void ft_striteri(char *s, void (*f)(unsigned int, char *)) {
  // s の各文字の番地を f に渡し、f にその場で書き換えさせる。新しい箱は作らない。
  // ft_strmapi との違いは、f が文字の値ではなく番地（&s[i]）を受け取ること。番地があれば元の箱に書ける。

  // 例: s = "xyz"、f が「番号 0 の文字を '#' にする」関数（テストの mark）
  //   i = 0   f(0, &s[0])   f が s[0] の箱に '#' を書く   s = "#yz"
  //   i = 1   f(1, &s[1])   何もしない
  //   i = 2   f(2, &s[2])   何もしない
  //   i = 3   s[3] = 00 → 止まる
  for (size_t i = 0; s[i] != '\0'; i++) f((unsigned int)i, &s[i]);
}
