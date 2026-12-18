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
  while (len > 0) {
    ssize_t written = write(fd, bytes, len);  // 実際に書けたバイト数（len より少ないことがある）
    if (written <= 0) return;
    bytes += written;
    len -= (size_t)written;
  }
}

void ft_putchar_fd(char c, int fd) { write_all(fd, &c, 1); }  // 引数 c の箱の番地を渡す

void ft_putstr_fd(const char *s, int fd) { write_all(fd, s, ft_strlen(s)); }

void ft_putendl_fd(const char *s, int fd) {
  // 文字列と改行を 2 回の write で書く。
  ft_putstr_fd(s, fd);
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
  char digits[11];
  size_t pos = sizeof digits;  // 次に書く箱の 1 つ後ろ。後ろから前へ詰める
  int negative = n < 0;
  if (n == 0) digits[--pos] = '0';
  for (; n != 0; n /= 10) {
    int digit = n % 10;  // 負の n では -9〜0
    digits[--pos] = (char)('0' + (digit < 0 ? -digit : digit));
  }
  if (negative) digits[--pos] = '-';
  write_all(fd, digits + pos, sizeof digits - pos);
}
