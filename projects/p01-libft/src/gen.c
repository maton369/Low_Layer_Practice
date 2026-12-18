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

// @brief s[start] から最大 len 文字を写した新しい文字列。start が strlen(s) 以上なら ""。
//
// 例: ft_substr("hello", 1, 3) → "ell"、ft_substr("hello", 3, 100) → "lo"（残りは 2 文字しかない）
//
//   i         0     1     2     3     4     5
//   s        'h'   'e'   'l'   'l'   'o'    00
//                  ^start <- len = 3 ->
//   戻り値   | 'e' | 'l' | 'l' |  00 |       新しく確保した 4 箱
//
// 箱の数は min(len, 残りの文字数) + 1。len をそのまま使うと、100 + 1 箱のように余分に確保する。
char *ft_substr(const char *s, unsigned int start, size_t len) {
  size_t slen = ft_strlen(s);
  if (start >= slen) return ft_strdup("");
  size_t n = slen - start;
  if (len < n) n = len;
  char *p = malloc(n + 1);
  if (p == NULL) return NULL;
  ft_memcpy(p, s + start, n);
  p[n] = '\0';
  return p;
}

// @brief a と b を続けた新しい文字列。箱は strlen(a) + strlen(b) + 1 個。
//
//   a        | 'f' | 'o' | 'o' |  00 |
//   b        | 'b' | 'a' | 'r' |  00 |
//   戻り値   | 'f' | 'o' | 'o' | 'b' | 'a' | 'r' |  00 |
//              <-- a の 3 文字 --> <-- b の 3 文字 -->  a の 00 は写さない
char *ft_strjoin(const char *a, const char *b) {
  size_t la = ft_strlen(a), lb = ft_strlen(b);
  char *p = malloc(la + lb + 1);
  if (p == NULL) return NULL;
  ft_memcpy(p, a, la);
  ft_memcpy(p + la, b, lb + 1);  // b の 00 も写す
  return p;
}

// @brief s の両端から、set に含まれる文字を取り除いた新しい文字列。
//
// 例: ft_strtrim("  xx hi xx  ", " x") → "hi"
//
//   i         0  1  2  3  4  5  6  7  8  9  10 11
//   s         _  _  x  x  _  h  i  _  x  x  _  _      （_ は空白）
//   前から    >  >  >  >  >  ^ b = 5                  set の文字なら進む
//   後ろから                    ^ e = 7  <  <  <  <  <  set の文字なら戻る（e は残す範囲の 1 つ後ろ）
//   残す範囲  s[5]〜s[6] の "hi"。ft_substr(s, b, e − b) で作る
//
// 全部が set の文字なら、b が末尾まで進んで e と同じになり、"" を返す（例: "xxxx" と "x"）。
char *ft_strtrim(const char *s, const char *set) {
  size_t b = 0, e = ft_strlen(s);
  while (s[b] != '\0' && ft_strchr(set, s[b]) != NULL) b++;  // 00 は ft_strchr で見つかってしまうので先に止める
  while (e > b && ft_strchr(set, s[e - 1]) != NULL) e--;
  return ft_substr(s, (unsigned int)b, e - b);
}

// 区切り文字 c で分けた、空でない部分（語）の数。語の始まりは「c でない文字で、前が c か先頭」。
static size_t count_words(const char *s, char c) {
  size_t n = 0;
  for (size_t i = 0; s[i] != '\0'; i++)
    if (s[i] != c && (i == 0 || s[i - 1] == c)) n++;
  return n;
}

// ft_split の途中で失敗したとき、確保済みの v[0]〜v[k-1] と v 自体を解放する。
static char **free_words(char **v, size_t k) {
  while (k > 0) free(v[--k]);
  free(v);
  return NULL;
}

// @brief s を c で区切った、空でない部分の配列。配列の最後の要素は NULL。
//
// 例: ft_split("  a b  cc ", ' ')
//
//   i         0  1  2  3  4  5  6  7  8  9
//   s         _  _  a  _  b  _  _  c  c  _      （_ は空白）
//   語              1     2        3--3          → 3 語。配列は 3 + 1 要素（最後の NULL の分）
//
// 戻り値は「番地の配列」。各要素は、別々に malloc した語の箱を指す。
//
//   v --> +------+------+------+------+
//         |  *   |  *   |  *   | NULL |     char * が 4 つ並んだ箱（1 つ 8 バイト）
//         +--|---+--|---+--|---+------+
//            v      v      v
//          "a"00  "b"00  "cc"00              それぞれ別の malloc
//
// 呼び出し側は v[0]、v[1]、v[2] と v 自体を free する。
// 途中の malloc が失敗したら、それまでに確保した語と v を解放して NULL を返す（作りかけを残さない）。
char **ft_split(const char *s, char c) {
  size_t words = count_words(s, c);
  char **v = malloc((words + 1) * sizeof *v);
  if (v == NULL) return NULL;
  size_t k = 0, i = 0;
  while (k < words) {
    while (s[i] == c) i++;  // 区切りを飛ばして語の先頭へ
    size_t start = i;
    while (s[i] != '\0' && s[i] != c) i++;  // 語の終わりへ
    v[k] = ft_substr(s, (unsigned int)start, i - start);
    if (v[k] == NULL) return free_words(v, k);
    k++;
  }
  v[k] = NULL;
  return v;
}

// @brief s の各文字に f(番号, 文字) を当てた結果を並べた新しい文字列。s は変えない。
//
// 例: f が奇数番目を大文字にする関数のとき、ft_strmapi("abcd", f) → "aBcD"
//
//   i         0     1     2     3
//   s        'a'   'b'   'c'   'd'
//   f(i, s[i]) 'a'  'B'   'c'   'D'    → 新しい箱に入れる
char *ft_strmapi(const char *s, char (*f)(unsigned int, char)) {
  size_t n = ft_strlen(s);
  char *p = malloc(n + 1);
  if (p == NULL) return NULL;
  for (size_t i = 0; i < n; i++) p[i] = f((unsigned int)i, s[i]);
  p[n] = '\0';
  return p;
}

// @brief s の各文字の番地を f に渡し、f にその場で書き換えさせる。新しい箱は作らない。
// ft_strmapi との違いは、f が文字の値ではなく番地（&s[i]）を受け取ること。番地があれば元の箱に書ける。
void ft_striteri(char *s, void (*f)(unsigned int, char *)) {
  for (size_t i = 0; s[i] != '\0'; i++) f((unsigned int)i, &s[i]);
}
