// 読む順番 4/5（全体の順番と依存は docs/varargs_basics.md の「読む順番」）
//   前に読む: src/spec.c
//   次に読む: src/ft_printf.c
//   このファイルが使う: src/out.c の out_bytes・out_repeat、p01-libft の ft_strlen
//   このファイルを使う: src/ft_printf.c（convert）
//
// 変換指定 1 つ分の値を va_list から取り出し、文字にして出力する。
//
// どの変換も、出力は次の 4 つの部分を左から並べたものになる（put_padded）。
//
//   [空白] [前置き] [0 埋め] [本体] [空白]
//    ^ 右寄せのとき                  ^ '-' フラグ（左寄せ）のとき
//
//   例: "%+08.3d" に 42
//     前置き "+"、本体 "42"、精度 3 → 0 埋め 1 個、幅 8 → 空白 4 個（精度があるので '0' フラグは無視）
//     "    +042"
//
// 動作は glibc の printf に合わせている。テストにない細かい動作のうち、examples/varargs.c で確かめたもの:
//   "%5%" は幅を無視して "%"、"%05c" は 0 フラグを無視して空白、NULL の "%.2s" は ""、NULL の "%8p" は "   (nil)"
#include <stdint.h>

#include "ft_printf_int.h"
#include "libft.h"

static void put_padded(t_out *out, const t_spec *spec, const char *prefix, size_t zeros, const char *body,
                       size_t body_len) {
  // 4 つの部分を並べて出力する。
  //
  // 以下の行ごとの例: 幅 8、前置き "+"、0 埋め 1 個、本体 "42"（"%+08.3d" に 42）

  // 前置きの長さ。"+" → 1
  size_t prefix_len = ft_strlen(prefix);

  // 空白以外の部分の長さ。1 + 1 + 2 = 4
  size_t used = prefix_len + zeros + body_len;

  // 幅に足りない分が空白の数。8 − 4 = 4。幅のほうが短ければ 0（はみ出しても切らない）。
  size_t spaces = (size_t)spec->width > used ? (size_t)spec->width - used : 0;

  // 右寄せ（'-' なし）なら、先に空白。
  //   "    "
  if (!spec->minus) out_repeat(out, ' ', spaces);

  // 前置き → 0 埋め → 本体の順。
  //   "    +"  →  "    +0"  →  "    +042"
  out_bytes(out, prefix, prefix_len);
  out_repeat(out, '0', zeros);
  out_bytes(out, body, body_len);

  // 左寄せ（'-' あり）なら、最後に空白。
  if (spec->minus) out_repeat(out, ' ', spaces);
}

static size_t to_digits(unsigned long long value, unsigned base, int upper, char *end) {
  // value を base 進数の数字にして、end の 1 つ前の箱から前へ詰める。数字の個数を返す。値 0 は "0" の 1 個。
  //
  // 以下の行ごとの例: value = 255、base = 16、upper = 0

  // 数字の文字の表。base 進数の 1 桁の値 d は、表の d 番目の文字になる。255 % 16 = 15 → 'f'
  const char *table = upper ? "0123456789ABCDEF" : "0123456789abcdef";

  // 書いた数字の個数。
  size_t count = 0;

  // 下の桁から 1 つずつ書く。do-while なので value = 0 でも 1 回は回り、"0" を書く。
  //   value = 255   255 % 16 = 15 → 'f' を end − 1 に   value = 15
  //   value = 15    15 % 16 = 15  → 'f' を end − 2 に   value = 0 → 止まる
  //   end − 2 から 2 個: "ff"
  do {
    *--end = table[value % base];
    value /= base;
    count++;
  } while (value != 0);

  return count;
}

static void put_number(t_out *out, const t_spec *spec, unsigned long long magnitude, const char *prefix,
                       unsigned base, int upper) {
  // 符号を外した値 magnitude を、前置き・精度・幅・フラグに従って出力する（%d %i %u %x %X %p 共通）。
  //
  // 以下の行ごとの例: "%08.3d" に 7（前置き ""、幅 8、精度 3、0 フラグあり）

  // 数字を作る箱。64 ビットの値は 10 進で最大 20 桁、16 進で 16 桁なので 32 個で足りる。
  //   digits  ? ? ? … ? '7'
  //                     ^ digits + 32 − 1（後ろから詰める）
  char digits[32];
  size_t len = to_digits(magnitude, base, upper, digits + sizeof digits);
  const char *body = digits + sizeof digits - len;

  // 精度 0 で値 0 なら、数字を 1 つも書かない（"%.0d" に 0 は ""）。
  if (spec->precision == 0 && magnitude == 0) len = 0;

  // 精度は「最低の桁数」。足りない分を 0 で埋める。精度 3、数字 1 桁 → 0 埋め 2 個（"007"）
  size_t zeros = spec->precision > (int)len ? (size_t)spec->precision - len : 0;

  // '0' フラグは、'-' がなく精度もないときだけ、幅の残りを 0 で埋める（空白の代わり）。
  // この例は精度 3 があるので使わない → 空白で埋める。"%05d" に 42 なら 0 埋め 3 個（"00042"）
  size_t prefix_len = ft_strlen(prefix);
  if (spec->zero && !spec->minus && spec->precision < 0 && (size_t)spec->width > prefix_len + len)
    zeros = (size_t)spec->width - prefix_len - len;

  // 並べて出力する。空白 5 個 + "00" + "7" → "     007"
  put_padded(out, spec, prefix, zeros, body, len);
}

static void conv_signed(t_out *out, const t_spec *spec, va_list *ap) {
  // %d と %i。int を 1 つ取り出す。
  //
  // 以下の行ごとの例: "%+d" に −42

  // va_list の次の引数を int として取り出す。*ap は呼び出し側の va_list そのもの（番地で受け取っている）。
  //   value = −42
  int value = va_arg(*ap, int);

  // 符号を外した大きさ。負の値を unsigned long long にすると 2^64 を足した値になるので、0 からそれを引くと大きさになる。
  // −value と書かないのは、INT_MIN（−2147483648）の符号を int のまま外すとあふれる（未定義動作）ため。
  //   (unsigned long long)(−42) = 2^64 − 42 → 0 − (2^64 − 42) = 42（符号なしの引き算は 2^64 で回り込む）
  unsigned long long magnitude = value < 0 ? 0ULL - (unsigned long long)value : (unsigned long long)value;

  // 前置き。負なら "-"（'+' や ' ' より優先）、'+' フラグなら "+"、' ' フラグなら " "、どれでもなければ ""。
  //   −42 は負 → "-"
  const char *prefix = value < 0 ? "-" : spec->plus ? "+" : spec->space ? " " : "";

  // "-" と "42" → "-42"
  put_number(out, spec, magnitude, prefix, 10, 0);
}

static void conv_unsigned(t_out *out, const t_spec *spec, va_list *ap) {
  // %u %x %X。unsigned int を 1 つ取り出す。
  //
  // 以下の行ごとの例: "%#x" に 255

  // 次の引数を unsigned int として取り出す。%u に −1 を渡すと、同じ 4 バイト（ff ff ff ff）を符号なしで読むので
  // 4294967295 になる（SUBJECT.md の問い 3）。
  //   value = 255
  unsigned value = va_arg(*ap, unsigned);

  // %u は 10 進、%x %X は 16 進。%X だけ大文字の数字（A〜F）。
  unsigned base = spec->conv == 'u' ? 10 : 16;
  int upper = spec->conv == 'X';

  // '#' フラグの 16 進には "0x"（%X は "0X"）を付ける。ただし値 0 には付けない（glibc の動作。"%#x" に 0 は "0"）。
  //   255 != 0 → "0x"
  const char *prefix = "";
  if (spec->hash && base == 16 && value != 0) prefix = upper ? "0X" : "0x";

  // "0x" と "ff" → "0xff"
  put_number(out, spec, value, prefix, base, upper);
}

static void conv_pointer(t_out *out, const t_spec *spec, va_list *ap) {
  // %p。番地を "0x" 付きの 16 進で書く。NULL は "(nil)"（glibc の動作）。
  //
  // 以下の行ごとの例: "%p" に番地 0xfffff32ea7d0

  // 次の引数を void * として取り出す。
  void *pointer = va_arg(*ap, void *);

  // NULL なら "(nil)" を幅だけ合わせて書く（精度と 0 フラグは使わない。"%8p" → "   (nil)"）。
  if (pointer == NULL) {
    put_padded(out, spec, "", 0, "(nil)", 5);
    return;
  }

  // 番地を整数（uintptr_t）にして、16 進で書く → "0xfffff32ea7d0"
  put_number(out, spec, (uintptr_t)pointer, "0x", 16, 0);
}

static void conv_string(t_out *out, const t_spec *spec, va_list *ap) {
  // %s。文字列の番地を取り出し、精度の文字数まで書く。
  //
  // 以下の行ごとの例: "%10.2s" に "abc"

  // 次の引数を文字列の番地として取り出す。
  const char *str = va_arg(*ap, const char *);

  // NULL は "(null)"。ただし精度が 6 未満なら ""（glibc の動作。examples/varargs.c で確かめた）。
  if (str == NULL) str = (spec->precision < 0 || spec->precision >= 6) ? "(null)" : "";

  // 書く文字数。精度があればそれより先は数えない（精度があるとき、文字列は 00 で終わっていなくてもよい（C17 7.21.6.1））。
  //   精度 2 → 'a' 'b' で止まる → len = 2
  size_t len = 0;
  while ((spec->precision < 0 || len < (size_t)spec->precision) && str[len] != '\0') len++;

  // 幅 10 → 空白 8 個 + "ab" → "        ab"
  put_padded(out, spec, "", 0, str, len);
}

static void conv_char(t_out *out, const t_spec *spec, va_list *ap) {
  // %c。1 文字を書く。

  // char は可変長引数では int に格上げされて渡る（既定の実引数の格上げ）。そのため int として取り出し、1 バイトにする。
  // va_arg(*ap, char) と書くと、渡された型（int）と違う型で取り出すことになり、未定義動作（SUBJECT.md の問い 1）。
  //   'x' → int 120 で渡る → ch = 120 = 'x'
  char ch = (char)va_arg(*ap, int);

  // 1 バイトを幅に合わせて書く。'\0' も 1 文字として書く。0 フラグは使わない（"%05c" → "    x"）。
  put_padded(out, spec, "", 0, &ch, 1);
}

void convert(t_out *out, const t_spec *spec, va_list *ap, const char *spec_text, size_t spec_len) {
  // 変換の文字で、どの関数を使うかを選ぶ。

  // 'd' 'i' → 符号付き
  if (spec->conv == 'd' || spec->conv == 'i')
    conv_signed(out, spec, ap);
  // 'u' 'x' 'X' → 符号なし
  else if (spec->conv == 'u' || spec->conv == 'x' || spec->conv == 'X')
    conv_unsigned(out, spec, ap);
  else if (spec->conv == 'p')
    conv_pointer(out, spec, ap);
  else if (spec->conv == 's')
    conv_string(out, spec, ap);
  else if (spec->conv == 'c')
    conv_char(out, spec, ap);
  // "%%" は '%' を 1 つ。幅などは無視する（glibc の動作。"%5%" → "%"）。va_list からは何も取り出さない。
  else if (spec->conv == '%')
    out_bytes(out, "%", 1);
  // 知らない変換の文字か、書式が "%" で終わった。読んだ指定の文字をそのまま書く（"%q" → "%q"）。
  // va_list からは取り出さない。この場合の動作が glibc と同じかは確かめていない（仕様の範囲外）。
  else
    out_bytes(out, spec_text, spec_len);
}
