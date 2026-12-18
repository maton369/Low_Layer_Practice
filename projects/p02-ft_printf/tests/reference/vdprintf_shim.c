// make validate 専用: glibc の vdprintf で作った「正しいはずの実装」。テスト自体の誤りを見つけるため。
// 課題の解答ではない（課題では printf の仲間を使えない）。
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>

#include "ft_printf.h"

int ft_printf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vdprintf(1, fmt, ap);
  va_end(ap);
  return r;
}
