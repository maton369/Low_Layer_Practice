// p02-ft_printf のテスト。fd 1 を pipe に付け替えて ft_printf の出力を読み戻し、snprintf の結果と比べる。
// 使い方: ./test_ft_printf [core|flags]（省略するとすべて）
#define _GNU_SOURCE
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../common/check.h"
#include "ft_printf.h"

// テストでは、警告の対象になる書式（"%-08d" の 0 フラグの無視など）をわざと使うので、このファイルだけ書式の警告を外す。
#pragma GCC diagnostic ignored "-Wformat"
#pragma GCC diagnostic ignored "-Wformat-extra-args"
#pragma GCC diagnostic ignored "-Wformat-overflow"
#pragma GCC diagnostic ignored "-Wformat-truncation"
#pragma GCC diagnostic ignored "-Wformat-zero-length"

static char got[8192];

// fd 1 を pipe に付け替える（capture_begin）。ft_printf の後に戻して、出力を got に読む（capture_end）。
static int cap_fds[2], cap_saved;
static void capture_begin(void) {
  cap_saved = dup(1);
  if (cap_saved < 0 || pipe(cap_fds) != 0) abort();
  dup2(cap_fds[1], 1);
  close(cap_fds[1]);
}
static void capture_end(void) {
  dup2(cap_saved, 1);
  close(cap_saved);
  ssize_t n = read(cap_fds[0], got, sizeof got - 1);
  got[n > 0 ? n : 0] = 0;
  close(cap_fds[0]);
}

// 同じ引数で snprintf と比べる（出力の内容と戻り値の両方）。
#define SAME(...)                                                   \
  do {                                                              \
    char want_[8192];                                               \
    int wr_ = snprintf(want_, sizeof want_, __VA_ARGS__);           \
    capture_begin();                                                \
    int gr_ = ft_printf(__VA_ARGS__);                               \
    capture_end();                                                  \
    check_total++;                                                  \
    if (strcmp(got, want_) != 0 || gr_ != wr_) {                    \
      check_failed++;                                               \
      fprintf(stderr, "  FAIL %s:%d: ft_printf(%s)\n    got  [%s] ret=%d\n    want [%s] ret=%d\n", \
              __FILE__, __LINE__, #__VA_ARGS__, got, gr_, want_, wr_); \
    }                                                               \
  } while (0)

static void test_core(void) {
  SAME("plain text");
  SAME("");
  SAME("%%");
  SAME("%c%c%c", 'a', '\0', 'z');  // NUL も 1 文字として書く
  SAME("[%s]", "hello");
  SAME("[%s]", "");
  SAME("[%s]", (char *)NULL);  // glibc は "(null)"
  int x;
  SAME("%p", (void *)&x);
  SAME("%p", (void *)NULL);  // glibc は "(nil)"
  SAME("%p", (void *)UINTPTR_MAX);
  int ints[] = {0, 1, -1, 42, -42, INT_MAX, INT_MIN};
  for (size_t i = 0; i < sizeof ints / sizeof *ints; i++) {
    SAME("%d|%i", ints[i], ints[i]);
    SAME("%u|%x|%X", (unsigned)ints[i], (unsigned)ints[i], (unsigned)ints[i]);
  }
  SAME("%u", UINT_MAX);
  SAME("mixed %s=%d (%x) %c%%", "n", 255, 255, '!');
}

static void test_flags(void) {
  SAME("[%5d][%-5d][%05d]", 42, 42, 42);
  SAME("[%.3d][%8.3d][%-8.3d][%08.3d]", 7, 7, 7, 7);  // 精度があると 0 フラグは無視される
  SAME("[%.0d][%.0d]", 0, 1);                            // 精度 0 で値 0 は何も書かない
  SAME("[%+d][% d][%+d][% d]", 5, 5, -5, -5);
  SAME("[%#x][%#X][%#x]", 255, 255, 0);                  // 値 0 には 0x を付けない
  SAME("[%10s][%-10s][%.2s][%10.2s]", "abc", "abc", "abc", "abc");
  SAME("[%5c][%-5c]", 'x', 'x');
  SAME("[%20p][%-20p]", (void *)0x1234, (void *)0x1234);
  SAME("[%-08d]", 3);  // - と 0 があれば - を優先
  SAME("[%5%]");
}

int main(int argc, char **argv) {
  struct { const char *name; void (*f)(void); } groups[] = {{"core", test_core}, {"flags", test_flags}};
  for (size_t g = 0; g < sizeof groups / sizeof *groups; g++) {
    int run = argc == 1;
    for (int i = 1; i < argc; i++) run |= strcmp(argv[i], groups[g].name) == 0;
    if (!run) continue;
    int before = check_failed;
    groups[g].f();
    printf("[%s] %s\n", check_failed == before ? " OK " : "FAIL", groups[g].name);
  }
  return check_report("p02-ft_printf");
}
