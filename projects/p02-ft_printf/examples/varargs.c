// 可変長引数が va_list でどう辿られるかを表示する（docs/varargs_basics.md の実行例）。
// 実行: docker compose run --rm lab bash -c 'cd projects/p02-ft_printf && make -s examples && ./build/varargs'
//
// va_list の中身（__gr_offs など）は AArch64 の Linux（AAPCS64）だけの非公開の欄。動作の観察のためだけに読む。
// 解答の src/ では使わない（ほかの CPU では va_list の形が違う）。
#include <stdarg.h>
#include <stdio.h>

#if defined(__aarch64__) && defined(__linux__)
// 構造体のコピーを受け取って表示する（AArch64 の va_list は配列ではなく構造体）。
static void show(const char *label, va_list ap) {
  printf("  %-24s __gr_offs = %4d  __stack = %p\n", label, ap.__gr_offs, ap.__stack);
}
#endif

static void demo(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  printf("sizeof(va_list) = %zu\n", sizeof(va_list));
#if defined(__aarch64__) && defined(__linux__)
  show("va_start の直後", ap);
  for (int k = 1; k <= 9; k++) {
    int v = va_arg(ap, int);
    char label[32];
    snprintf(label, sizeof label, "%d 個目を取り出した後", k);
    printf("    va_arg(ap, int) = %d\n", v);
    show(label, ap);
  }
#endif
  va_end(ap);
}

int main(void) {
  // fmt は x0、続く 7 個は x1〜x7、残りの 2 個はスタックで渡る（AAPCS64）。
  demo("9 個の int", 1, 2, 3, 4, 5, 6, 7, 8, 9);

  // char は可変長引数では int に格上げされて渡る（既定の実引数の格上げ）。
  printf("\nglibc の動作の確認:\n");
  char b[64];
  snprintf(b, sizeof b, "[%5%]");             printf("  \"[%%5%%]\"            -> %s\n", b);
  snprintf(b, sizeof b, "[%.2s]", (char *)0);  printf("  \"[%%.2s]\" NULL      -> %s\n", b);
  snprintf(b, sizeof b, "[%.6s]", (char *)0);  printf("  \"[%%.6s]\" NULL      -> %s\n", b);
  snprintf(b, sizeof b, "[%8s]", (char *)0);   printf("  \"[%%8s]\" NULL       -> %s\n", b);
  snprintf(b, sizeof b, "[%8p]", (void *)0);   printf("  \"[%%8p]\" NULL       -> %s\n", b);
  snprintf(b, sizeof b, "[%08x]", 255u);       printf("  \"[%%08x]\" 255       -> %s\n", b);
  snprintf(b, sizeof b, "[%#08x]", 255u);      printf("  \"[%%#08x]\" 255      -> %s\n", b);
  snprintf(b, sizeof b, "[%+05d]", 42);        printf("  \"[%%+05d]\" 42       -> %s\n", b);
  snprintf(b, sizeof b, "[%+u]", 42u);         printf("  \"[%%+u]\" 42         -> %s\n", b);
  snprintf(b, sizeof b, "[%05c]", 'x');        printf("  \"[%%05c]\" 'x'       -> %s\n", b);
  snprintf(b, sizeof b, "[%#.0x]", 0u);        printf("  \"[%%#.0x]\" 0        -> %s\n", b);
  snprintf(b, sizeof b, "[%.0p]", (void *)0);  printf("  \"[%%.0p]\" NULL      -> %s\n", b);
  return 0;
}
