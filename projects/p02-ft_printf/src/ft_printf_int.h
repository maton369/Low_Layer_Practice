// 読む順番 1/5（全体の順番と依存は docs/varargs_basics.md の「読む順番」）
//   前に読む: docs/varargs_basics.md
//   次に読む: src/out.c
//   このファイルが使う: なし
//   このファイルを使う: src/ の全ファイル
//
// p02-ft_printf の内部だけで使う型と関数の宣言。公開するのは include/ft_printf.h の ft_printf だけ。
#ifndef FT_PRINTF_INT_H
#define FT_PRINTF_INT_H

#include <stdarg.h>
#include <stddef.h>

// ---- 出力（out.c） ----
//
// 書く内容をいったん buf にため、一杯になったときと最後にまとめて write する。
// 1 文字ずつ write すると、文字の数だけシステムコール（OS への依頼）が起きて遅い（SUBJECT.md の問い 5）。
//
//   t_out の箱（OUT_BUF_SIZE = 1024）。例: "n=   4" の 6 バイトをためたところ
//   +------+------------------------------+-------+-------+--------+
//   |  fd  |  buf (1024 bytes)            |  len  | total | failed |
//   +------+------------------------------+-------+-------+--------+
//   |  1   | n = _ _ _ 4 ? ? ? ...        |   6   |   6   |   0    |   （_ は空白、? はまだ使っていない箱）
//   +------+------------------------------+-------+-------+--------+
//            ^ buf[0]    ^ buf[6]（= buf[len]）に次の文字が入る
//
//   fd:     書き込み先（ft_printf では 1 = 標準出力）
//   len:    buf にたまっている、まだ write していないバイト数
//   total:  ft_printf がこれまでに出力したバイト数（戻り値になる）
//   failed: write が失敗したら 1。以後は何も書かず、最後に -1 を返す
#define OUT_BUF_SIZE 1024

typedef struct s_out {
  int fd;
  char buf[OUT_BUF_SIZE];
  size_t len;
  long total;
  int failed;
} t_out;

void out_init(t_out *out, int fd);
void out_bytes(t_out *out, const char *bytes, size_t len);
void out_repeat(t_out *out, char ch, size_t count);
int out_finish(t_out *out);

// ---- 書式の 1 つ分（spec.c） ----
//
// "%-08.3x" のような 1 つの変換指定を読んだ結果。
//
//   %   -   0   8   .   3   x
//       ^^^^^   ^   ^^^^^   ^
//       フラグ  幅  精度    変換の文字
//
//   minus・zero・plus・space・hash: フラグ '-' '0' '+' ' ' '#' があれば 1
//   width:     幅（最低この文字数になるよう空白か 0 で埋める）。なければ 0
//   precision: 精度（整数は最低の桁数、文字列は最大の文字数）。なければ -1
//   conv:      変換の文字（'d' 'x' 's' など）。書式が % で終わったら '\0'
typedef struct s_spec {
  int minus;
  int zero;
  int plus;
  int space;
  int hash;
  int width;
  int precision;
  char conv;
} t_spec;

const char *parse_spec(const char *after_percent, t_spec *spec);

// ---- 変換（conv.c） ----
//
// ap は va_list の番地で渡す。va_list を値で別の関数に渡して va_arg すると、呼び出し側の ap は
// その後使えなくなる（C17 7.16 の規定）。番地で渡せば、呼んだ先で進めた位置が呼び出し側にも残る。
void convert(t_out *out, const t_spec *spec, va_list *ap, const char *spec_text, size_t spec_len);

#endif
