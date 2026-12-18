// p02-ft_printf: printf の書式の一部を自作する。仕様は SUBJECT.md。このヘッダは変更しない。
#ifndef FT_PRINTF_H
#define FT_PRINTF_H

// 標準出力（fd 1）に write(2) で直接書く（stdio のバッファを使わない）。
// 戻り値: 書いたバイト数。write が失敗したら -1。
int ft_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
