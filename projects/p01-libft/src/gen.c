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
  size_t s_len = ft_strlen(s);
  if (start >= s_len) return ft_strdup("");
  size_t copy_len = s_len - start;  // start から後ろに残っている文字数
  if (len < copy_len) copy_len = len;
  char *sub = malloc(copy_len + 1);
  if (sub == NULL) return NULL;
  ft_memcpy(sub, s + start, copy_len);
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
  size_t a_len = ft_strlen(a), b_len = ft_strlen(b);
  char *joined = malloc(a_len + b_len + 1);
  if (joined == NULL) return NULL;
  ft_memcpy(joined, a, a_len);
  ft_memcpy(joined + a_len, b, b_len + 1);  // b の 00 も写す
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
  size_t begin = 0, end = ft_strlen(s);
  while (s[begin] != '\0' && ft_strchr(set, s[begin]) != NULL) begin++;  // 00 は ft_strchr で見つかってしまうので先に止める
  while (end > begin && ft_strchr(set, s[end - 1]) != NULL) end--;
  return ft_substr(s, (unsigned int)begin, end - begin);
}

static size_t count_words(const char *s, char c) {
  // 区切り文字 c で分けた、空でない部分（語）の数。語の始まりは「c でない文字で、前が c か先頭」。
  size_t count = 0;
  for (size_t i = 0; s[i] != '\0'; i++)
    if (s[i] != c && (i == 0 || s[i - 1] == c)) count++;
  return count;
}

static char **free_words(char **words, size_t count) {
  // ft_split の途中で失敗したとき、確保済みの words[0]〜words[count-1] と words 自体を解放する。
  while (count > 0) free(words[--count]);
  free(words);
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
  size_t word_count = count_words(s, c);
  char **words = malloc((word_count + 1) * sizeof *words);  // 語の番地の箱 + 最後の NULL の箱
  if (words == NULL) return NULL;
  size_t done = 0, pos = 0;  // done: 作り終えた語の数、pos: s の中の読む位置
  while (done < word_count) {
    while (s[pos] == c) pos++;  // 区切りを飛ばして語の先頭へ
    size_t word_start = pos;
    while (s[pos] != '\0' && s[pos] != c) pos++;  // 語の終わりへ
    words[done] = ft_substr(s, (unsigned int)word_start, pos - word_start);
    if (words[done] == NULL) return free_words(words, done);
    done++;
  }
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
  size_t len = ft_strlen(s);
  char *mapped = malloc(len + 1);
  if (mapped == NULL) return NULL;
  for (size_t i = 0; i < len; i++) mapped[i] = f((unsigned int)i, s[i]);
  mapped[len] = '\0';
  return mapped;
}

void ft_striteri(char *s, void (*f)(unsigned int, char *)) {
  // s の各文字の番地を f に渡し、f にその場で書き換えさせる。新しい箱は作らない。
  // ft_strmapi との違いは、f が文字の値ではなく番地（&s[i]）を受け取ること。番地があれば元の箱に書ける。
  for (size_t i = 0; s[i] != '\0'; i++) f((unsigned int)i, &s[i]);
}
