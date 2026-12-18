// projects/ のテストで使う小さな検査の仕組み。
// CHECK が失敗すると場所と式を表示して数える。最後に check_report() が失敗の数を返す（0 なら成功）。
// テスト用の基盤なので、課題の実装からは使わない。
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>

static int check_total, check_failed;

#define CHECK(cond)                                                         \
  do {                                                                      \
    check_total++;                                                          \
    if (!(cond)) {                                                          \
      check_failed++;                                                       \
      fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
    }                                                                       \
  } while (0)

// 期待値と実際の値を表示する版（整数）。
#define CHECK_EQ_LONG(got, want)                                            \
  do {                                                                      \
    long long g_ = (long long)(got), w_ = (long long)(want);                \
    check_total++;                                                          \
    if (g_ != w_) {                                                         \
      check_failed++;                                                       \
      fprintf(stderr, "  FAIL %s:%d: %s == %lld, want %lld\n", __FILE__,    \
              __LINE__, #got, g_, w_);                                      \
    }                                                                       \
  } while (0)

// 文字列（NULL も扱う）。
#define CHECK_EQ_STR(got, want)                                             \
  do {                                                                      \
    const char *g_ = (got), *w_ = (want);                                   \
    check_total++;                                                          \
    if ((g_ == NULL) != (w_ == NULL) || (g_ && strcmp(g_, w_) != 0)) {      \
      check_failed++;                                                       \
      fprintf(stderr, "  FAIL %s:%d: %s == \"%s\", want \"%s\"\n", __FILE__,\
              __LINE__, #got, g_ ? g_ : "(null)", w_ ? w_ : "(null)");      \
    }                                                                       \
  } while (0)

static int check_report(const char *name) {
  printf("%s: %d/%d checks passed\n", name, check_total - check_failed, check_total);
  return check_failed == 0 ? 0 : 1;
}

#endif
