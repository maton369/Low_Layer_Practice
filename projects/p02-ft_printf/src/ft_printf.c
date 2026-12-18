// 読む順番 5/5（全体の順番と依存は docs/varargs_basics.md の「読む順番」）
//   前に読む: src/conv.c
//   次に読む: なし（p02 はここで終わり。次の課題は p03-get_next_line）
//   このファイルが使う: src/out.c（out_init・out_bytes・out_finish）、src/spec.c（parse_spec）、src/conv.c（convert）
//   このファイルを使う: なし（公開する関数。契約は include/ft_printf.h）
//
// ft_printf の全体の流れ。書式文字列を前から読み、ふつうの文字はそのまま、"%" から始まる変換指定は
// 値に置き換えて出力する。
//
//   書式   n=%5d!
//          ^^         そのまま出す
//            ^^^      変換指定。42 を幅 5 の "   42" に置き換える
//               ^     そのまま出す
//   出力   n=   42!
#include <stdarg.h>

#include "ft_printf.h"
#include "ft_printf_int.h"

int ft_printf(const char *fmt, ...) {
  // 以下の行ごとの例: ft_printf("n=%5d!", 42)

  // 出力をためる箱を用意する。fd 1（標準出力）へ書く。
  //   out  | fd 1 | buf ??? | len 0 | total 0 | failed 0 |
  t_out out;
  out_init(&out, 1);

  // 可変長引数を辿る準備。va_start は「fmt の次の引数から」辿れるように ap を設定する。
  // AArch64 の Linux では、fmt は x0、42 は x1 レジスタで渡り、va_start がレジスタの値を保存した場所を ap に覚える
  // （docs/varargs_basics.md に、実際に ap の中身を表示した結果がある）。
  va_list ap;
  va_start(ap, fmt);

  // 書式の中の、次に読む位置。
  const char *pos = fmt;

  // 書式の終わり（00）まで繰り返す。
  //   1 周目: "n=" をそのまま出す
  //   2 周目: "%5d" を 42 に置き換えて出す
  //   3 周目: "!" をそのまま出す
  while (*pos != '\0') {
    // "%" でない文字は、次の "%" か終わりまでをまとめて出す。
    //   pos = "n=%5d!" → run_end = "%5d!" の位置。"n=" の 2 バイトを出す
    if (*pos != '%') {
      const char *run_end = pos;
      while (*run_end != '\0' && *run_end != '%') run_end++;
      out_bytes(&out, pos, (size_t)(run_end - pos));
      pos = run_end;
      continue;
    }

    // "%" から始まる変換指定を読む。spec_start は "%" の位置（知らない変換のときにそのまま書くため）。
    //   pos = "%5d!" → parse_spec は "5d!" を読み、spec = { width 5, conv 'd', ほか 0 }、pos = "!"
    const char *spec_start = pos;
    t_spec spec;
    pos = parse_spec(pos + 1, &spec);

    // 値を取り出して出力する。ap は番地で渡す（呼んだ先で進めた位置を、次の変換でも使うため）。
    //   va_arg で 42 を取り出し、"   42" を出す
    convert(&out, &spec, &ap, spec_start, (size_t)(pos - spec_start));
  }

  // 可変長引数の辿りを終える（va_start と必ず組にする）。
  va_end(ap);

  // たまった分を write して、書いたバイト数を返す。"n=   42!" → 8。write が失敗していたら −1。
  return out_finish(&out);
}
