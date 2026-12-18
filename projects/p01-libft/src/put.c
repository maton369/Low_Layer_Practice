// 読む順番 6/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/gen.c
//   次に読む: src/list.c
//   このファイルが使う: str.c の ft_strlen（ft_putstr_fd の中）
//   このファイルを使う: なし（ライブラリの中では呼ばれない）
//
// p01-libft: ファイル記述子（fd）への出力。契約は include/libft.h、仕様は SUBJECT.md。
//
// write(fd, 番地, n) はシステムコール。ここで処理が OS（カーネル）に移り、
// 「番地から n バイト」が fd の先（端末・ファイル・pipe）へ送られる。fd の仕組みは 02-1。
//
//   プロセスのメモリ                         カーネル                 fd 1 の先
//   | 'h' | 'i' | '\n' |  --write(1, 番地, 3)-->  fd の表で行き先を引く  -->  端末に "hi" と改行
//
// write は頼んだより少ないバイト数で戻ることがある（pipe が一杯のときなど）。そのため全部書けるまで繰り返す。
// エラー（-1）のときは諦める（この契約には戻り値がなく、呼び出し側に伝える手段がないため）。
#include <unistd.h>

#include "libft.h"

static void write_all(int fd, const char *bytes, size_t len) {
  // bytes から len バイトを、全部書けるまで write を繰り返す。
  //
  // 以下の行ごとの例: len = 10000 で、1 回目の write が 4096 バイトしか書けなかった場合

  // 書き残しがある間、繰り返す。
  while (len > 0) {
    // OS に「bytes から len バイトを fd へ」と頼む。戻り値は実際に書けたバイト数、エラーなら −1。
    // ssize_t は、size_t と同じ大きさで負も表せる型（−1 を返すため）。
    //   1 回目: write(fd, 番地 B, 10000) → 4096
    ssize_t written = write(fd, bytes, len);

    // エラー（−1）か、1 バイトも書けなかった（0）なら諦める。戻り値がない関数なので、呼び出し側には伝えられない。
    if (written <= 0) return;

    // 書けた分だけ、次に書く場所を後ろへずらす。番地 B → 番地 B + 4096
    bytes += written;

    // 書き残しを減らす。10000 − 4096 = 5904 → 次の write でこの続きを頼む
    len -= (size_t)written;
  }
}

void ft_putchar_fd(char c, int fd) {
  // 1 文字を書く。write は「番地から何バイト」で頼むので、引数 c の箱の番地（&c）と 1 バイトを渡す。
  //   c（例: 番地 7f0）  | 'Z' |    → write_all(fd, 7f0, 1)
  write_all(fd, &c, 1);
}

void ft_putstr_fd(const char *s, int fd) {
  // 文字列を書く。00 は書かない（端末に送るのは文字だけ）。
  //   s = "hello"（番地 080）  | 'h' | 'e' | 'l' | 'l' | 'o' |  00 |   → write_all(fd, 080, 5)
  write_all(fd, s, ft_strlen(s));
}

void ft_putendl_fd(const char *s, int fd) {
  // 文字列と改行を 2 回の write で書く。

  // "line" の 4 バイトを書く。
  ft_putstr_fd(s, fd);

  // 改行の 1 バイト（'\n' = 10）を書く。fd の先には "line\n" が届く。
  ft_putchar_fd('\n', fd);
}

void ft_putnbr_fd(int n, int fd) {
  // n を 10 進数で書く。INT_MIN を含む。
  // 箱を 11 個用意して後ろから桁を詰め、1 回の write で書く（1 桁ずつ write するとシステムコールが桁数ぶん増える）。
  //
  // 例: ft_putnbr_fd(-2147483648, fd)
  //
  //   i       0   1   2   3   4   5   6   7   8   9   10
  //   digits '-' '2' '1' '4' '7' '4' '8' '3' '6' '4' '8'
  //           ^ ここから 11 バイトを write                 ← 桁は i = 10 から前へ詰めた
  //
  // 桁の出し方は ft_itoa と同じく n を負のまま割る（INT_MIN の符号を外すとあふれるため）。
  // int の 10 進数は最大 10 桁、符号を入れて 11 文字。

  // 以下の行ごとの例: n = −305

  // 11 個の箱の配列。この関数の中だけで使う（スタックに置かれ、関数が終わると消える。malloc は要らない）。
  //   i        0   1   2   3   4   5   6   7   8   9   10
  //   digits   ?   ?   ?   ?   ?   ?   ?   ?   ?   ?   ?
  char digits[11];

  // 次に書く箱の 1 つ後ろ。最初は 11（配列の外の 1 つ後ろ）。digits[--pos] で 10 から前へ詰める。
  size_t pos = sizeof digits;

  // 負だったかを先に覚えておく（n は 0 まで割っていくため）。−305 → 1
  int negative = n < 0;

  // n == 0 は下のループが回らないので、'0' を 1 つ書く。
  if (n == 0) digits[--pos] = '0';

  // 下の桁から後ろの箱へ詰める（ft_itoa と同じ）。
  //   n = −305   digit = −5   digits[10] = '5'   n = −30
  //   n = −30    digit = 0    digits[9]  = '0'   n = −3
  //   n = −3     digit = −3   digits[8]  = '3'   n = 0 → 止まる
  for (; n != 0; n /= 10) {
    // 一番下の桁。負の n では −9〜0。
    int digit = n % 10;

    // 符号を外して文字にし、pos を 1 減らした箱に書く。
    digits[--pos] = (char)('0' + (digit < 0 ? -digit : digit));
  }

  // 負なら、数字の前の箱に '-' を書く。digits[7] = '-'
  //   i        0   1   2   3   4   5   6   7   8   9   10
  //   digits   ?   ?   ?   ?   ?   ?   ?  '-' '3' '0' '5'
  //                                        ^ pos = 7
  if (negative) digits[--pos] = '-';

  // pos から最後までの 11 − 7 = 4 バイト（"-305"）を 1 回で書く。00 は書かない。
  write_all(fd, digits + pos, sizeof digits - pos);
}
