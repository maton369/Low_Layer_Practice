// 読む順番 3/5（全体の順番と依存は docs/varargs_basics.md の「読む順番」）
//   前に読む: src/out.c
//   次に読む: src/conv.c
//   このファイルが使う: p01-libft の ft_isdigit・ft_strchr
//   このファイルを使う: src/ft_printf.c（parse_spec）
//
// 変換指定 1 つ（"%" の次の文字から、変換の文字まで）を読んで t_spec にする。t_spec の図は ft_printf_int.h。
//
// 書式は決まった順に並ぶので、前から順に「フラグ → 幅 → 精度 → 変換の文字」と読む（状態が 4 つの状態機械）。
//
//   "%-08.3x" の "%" の次から
//   文字   -       0       8       .       3       x
//   状態   フラグ  フラグ  幅      精度    精度    変換
#include <limits.h>

#include "ft_printf_int.h"
#include "libft.h"

static const char *read_number(const char *pos, int *value) {
  // pos から続く数字を 10 進数として読み、value に入れる。数字の後ろの位置を返す。
  //
  // 以下の行ごとの例: pos が "12x" を指す

  // 読んだ値。
  int number = 0;

  // 数字が続く間、1 桁ずつ足す。
  //   '1' → number = 0 × 10 + 1 = 1
  //   '2' → number = 1 × 10 + 2 = 12
  //   'x' → 数字でない → 止まる
  while (ft_isdigit(*pos)) {
    // 次の桁を足すと int を超えるなら、INT_MAX で止める（とても長い数字の書式で、あふれ（未定義動作）を起こさない）。
    if (number > (INT_MAX - (*pos - '0')) / 10)
      number = INT_MAX;
    else
      number = number * 10 + (*pos - '0');
    pos++;
  }

  // 12 を value の箱に書き、'x' の位置を返す。
  *value = number;
  return pos;
}

const char *parse_spec(const char *after_percent, t_spec *spec) {
  // after_percent は "%" の次の文字の番地。読み終えた位置（変換の文字の次）を返す。
  //
  // 以下の行ごとの例: "%-08.3x" の "-08.3x" を読む

  // 何もない状態から始める。精度は「なし」を表す −1。
  //   spec  | minus 0 | zero 0 | plus 0 | space 0 | hash 0 | width 0 | precision -1 | conv ? |
  const char *pos = after_percent;
  spec->minus = 0;
  spec->zero = 0;
  spec->plus = 0;
  spec->space = 0;
  spec->hash = 0;
  spec->width = 0;
  spec->precision = -1;

  // 状態 1: フラグ。'-' '0' '+' ' ' '#' が続く間、対応する欄を 1 にする（順番は自由、重なってもよい）。
  //   '-' → minus = 1
  //   '0' → zero = 1
  //   '8' → フラグでない → 次の状態へ
  // ft_strchr("-0+ #", *pos) は、*pos がその 5 文字のどれかなら NULL 以外。*pos が 00 のときは
  // ft_strchr が終わりの 00 を見つけてしまうので、先に 00 でないことを確かめる。
  while (*pos != '\0' && ft_strchr("-0+ #", *pos) != NULL) {
    if (*pos == '-') spec->minus = 1;
    if (*pos == '0') spec->zero = 1;
    if (*pos == '+') spec->plus = 1;
    if (*pos == ' ') spec->space = 1;
    if (*pos == '#') spec->hash = 1;
    pos++;
  }

  // 状態 2: 幅。数字があれば読む。"8" → width = 8、pos は '.' へ
  // （先頭の '0' はフラグとして読み終えているので、ここに来る数字は 1〜9 で始まる）
  pos = read_number(pos, &spec->width);

  // 状態 3: 精度。'.' があれば、続く数字を読む。'.' の後に数字がなければ精度 0（"%.d" は "%.0d" と同じ）。
  //   '.' → pos は '3' へ → read_number で precision = 3、pos は 'x' へ
  if (*pos == '.') pos = read_number(pos + 1, &spec->precision);

  // 状態 4: 変換の文字。'x' を conv に入れる。書式が "%" で終わっていたら '\0' が入る。
  //   spec  | minus 1 | zero 1 | plus 0 | space 0 | hash 0 | width 8 | precision 3 | conv 'x' |
  spec->conv = *pos;

  // 変換の文字の次の位置を返す。'\0' のときは進めない（文字列の外を指さないため）。
  return *pos != '\0' ? pos + 1 : pos;
}
