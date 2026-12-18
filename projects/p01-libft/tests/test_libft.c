// p01-libft のテスト。libc に同じ関数があるものは libc と比べ、ないものは期待値と比べる。
// 使い方: ./test_libft [グループ名...]（省略するとすべて）。グループ: ctype mem str conv gen put list
#define _DEFAULT_SOURCE  // glibc の strlcpy・strlcat の宣言のため
#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../common/check.h"
#include "libft.h"

static uint64_t rng = 0x9E3779B97F4A7C15u;
static uint64_t next_rand(void) {
  rng ^= rng << 13;
  rng ^= rng >> 7;
  rng ^= rng << 17;
  return rng;
}

static int sign(int x) { return (x > 0) - (x < 0); }

static void test_ctype(void) {
  for (int c = -1; c <= 255; c++) {  // EOF と unsigned char のすべての値
    CHECK(!!ft_isalpha(c) == !!isalpha(c));
    CHECK(!!ft_isdigit(c) == !!isdigit(c));
    CHECK(!!ft_isalnum(c) == !!isalnum(c));
    CHECK(!!ft_isascii(c) == !!isascii(c));
    CHECK(!!ft_isprint(c) == !!isprint(c));
    CHECK(ft_toupper(c) == toupper(c));
    CHECK(ft_tolower(c) == tolower(c));
  }
}

static void test_mem(void) {
  unsigned char a[64], b[64];
  for (int round = 0; round < 1000; round++) {
    size_t n = next_rand() % 64;
    int c = (int)(next_rand() % 512) - 128;  // unsigned char に変換される値（範囲外の int を含む）
    memset(a, 0x55, sizeof a);
    memset(b, 0x55, sizeof b);
    CHECK(ft_memset(a, c, n) == a);
    memset(b, c, n);
    CHECK(memcmp(a, b, sizeof a) == 0);  // n バイトの外は変えない

    for (size_t i = 0; i < sizeof a; i++) a[i] = (unsigned char)next_rand(), b[i] = a[i];
    ft_bzero(a + 3, n > 60 ? 60 : n);
    memset(b + 3, 0, n > 60 ? 60 : n);
    CHECK(memcmp(a, b, sizeof a) == 0);

    unsigned char src[64], d1[64] = {0}, d2[64] = {0};
    for (size_t i = 0; i < sizeof src; i++) src[i] = (unsigned char)next_rand();
    CHECK(ft_memcpy(d1, src, n) == d1);
    memcpy(d2, src, n);
    CHECK(memcmp(d1, d2, sizeof d1) == 0);

    // memmove: 重なる両方向
    size_t off = next_rand() % 16, len = next_rand() % 40;
    memcpy(a, src, sizeof a);
    memcpy(b, src, sizeof b);
    CHECK(ft_memmove(a + off, a, len) == a + off);
    memmove(b + off, b, len);
    CHECK(memcmp(a, b, sizeof a) == 0);
    memcpy(a, src, sizeof a);
    memcpy(b, src, sizeof b);
    ft_memmove(a, a + off, len);
    memmove(b, b + off, len);
    CHECK(memcmp(a, b, sizeof a) == 0);

    int needle = (int)(next_rand() % 8) + 250;  // 0xFA〜0x101: unsigned char への変換を含む
    CHECK(ft_memchr(src, needle, n) == memchr(src, needle, n));

    memcpy(a, src, sizeof a);
    if (n > 0) a[next_rand() % n] ^= (unsigned char)(1 + next_rand() % 255);
    CHECK(sign(ft_memcmp(a, src, n)) == sign(memcmp(a, src, n)));
  }
  CHECK(ft_memcpy(NULL, NULL, 0) == NULL);  // n == 0 ならポインタを読まない
}

static const char *strs[] = {"", "a", "hello", "hello world", "\x80\xff", "ab\0cd", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
enum { NSTR = sizeof strs / sizeof *strs };

static void test_str(void) {
  for (int i = 0; i < NSTR; i++) {
    const char *s = strs[i];
    CHECK_EQ_LONG(ft_strlen(s), strlen(s));
    for (int c = 0; c < 256; c += 17) {
      CHECK(ft_strchr(s, c) == strchr(s, c));
      CHECK(ft_strrchr(s, c) == strrchr(s, c));
    }
    CHECK(ft_strchr(s, '\0') == s + strlen(s));  // 終端の NUL も探せる
    CHECK(ft_strchr(s, 'l' + 256) == strchr(s, 'l'));  // char に変換する
    for (int j = 0; j < NSTR; j++)
      for (size_t n = 0; n < 14; n++) CHECK(sign(ft_strncmp(s, strs[j], n)) == sign(strncmp(s, strs[j], n)));
    for (size_t size = 0; size < 16; size++) {
      char d1[32], d2[32];
      memset(d1, 'X', sizeof d1);
      memset(d2, 'X', sizeof d2);
      CHECK_EQ_LONG(ft_strlcpy(d1, s, size), strlcpy(d2, s, size));
      CHECK(memcmp(d1, d2, sizeof d1) == 0);
      strcpy(d1, "pre");
      strcpy(d2, "pre");
      CHECK_EQ_LONG(ft_strlcat(d1, s, size), strlcat(d2, s, size));
      CHECK(memcmp(d1, d2, 20) == 0);
    }
    char *dup = ft_strdup(s);
    CHECK_EQ_STR(dup, s);
    CHECK(dup != s);
    free(dup);
  }
  // strnstr（glibc にないので期待値）
  const char *hay = "Foo Bar Baz";
  CHECK(ft_strnstr(hay, "Bar", 11) == hay + 4);
  CHECK(ft_strnstr(hay, "Bar", 6) == NULL);  // len の中に全部は入らない
  CHECK(ft_strnstr(hay, "Bar", 7) == hay + 4);
  CHECK(ft_strnstr(hay, "", 0) == hay);       // 空の needle は hay を返す
  CHECK(ft_strnstr(hay, "Baz", 100) == hay + 8);
  CHECK(ft_strnstr(hay, "Bazz", 100) == NULL);
  CHECK(ft_strnstr("aaab", "aab", 4) != NULL);  // 途中で一致に失敗した後の再開
}

static void test_conv(void) {
  const char *in[] = {"0", "42", "-42", "+7", "  \t\n\v\f\r123", "12abc", "abc", "", "-", "+-1", "2147483647", "-2147483648", "007"};
  for (size_t i = 0; i < sizeof in / sizeof *in; i++) CHECK_EQ_LONG(ft_atoi(in[i]), atoi(in[i]));

  int nums[] = {0, 1, -1, 9, 10, -10, 12345, INT_MAX, INT_MIN};
  for (size_t i = 0; i < sizeof nums / sizeof *nums; i++) {
    char want[16];
    snprintf(want, sizeof want, "%d", nums[i]);
    char *got = ft_itoa(nums[i]);
    CHECK_EQ_STR(got, want);
    free(got);
  }

  int *z = ft_calloc(10, sizeof *z);
  CHECK(z != NULL);
  if (z) {
    for (int i = 0; i < 10; i++) CHECK(z[i] == 0);
    free(z);
  }
  CHECK(ft_calloc(SIZE_MAX / 2, 4) == NULL);  // 掛け算があふれる
  void *e = ft_calloc(0, 8);                  // 0 個: NULL か free できるポインタ
  free(e);
}

static char up_odd(unsigned int i, char c) { return (i % 2) ? (char)toupper((unsigned char)c) : c; }
static void mark(unsigned int i, char *c) { if (i == 0) *c = '#'; }

static void free_split(char **v) {
  if (!v) return;
  for (char **p = v; *p; p++) free(*p);
  free(v);
}

static void check_split(const char *s, char c, const char *const *want) {
  char **got = ft_split(s, c);
  CHECK(got != NULL);
  if (!got) return;
  size_t i = 0;
  for (; want[i]; i++) CHECK_EQ_STR(got[i], want[i]);
  CHECK(got[i] == NULL);
  free_split(got);
}

static void test_gen(void) {
  char *p;
  p = ft_substr("hello", 1, 3);   CHECK_EQ_STR(p, "ell");   free(p);
  p = ft_substr("hello", 3, 100); CHECK_EQ_STR(p, "lo");    free(p);
  p = ft_substr("hello", 5, 2);   CHECK_EQ_STR(p, "");      free(p);
  p = ft_substr("hello", 99, 2);  CHECK_EQ_STR(p, "");      free(p);
  p = ft_strjoin("foo", "bar");   CHECK_EQ_STR(p, "foobar"); free(p);
  p = ft_strjoin("", "");         CHECK_EQ_STR(p, "");      free(p);
  p = ft_strtrim("  xx hi xx  ", " x"); CHECK_EQ_STR(p, "hi"); free(p);
  p = ft_strtrim("xxxx", "x");    CHECK_EQ_STR(p, "");      free(p);
  p = ft_strtrim("abc", "");      CHECK_EQ_STR(p, "abc");   free(p);
  check_split("  a b  cc ", ' ', (const char *const[]){"a", "b", "cc", NULL});
  check_split("", ' ', (const char *const[]){NULL});
  check_split(",,,", ',', (const char *const[]){NULL});
  check_split("one", ',', (const char *const[]){"one", NULL});
  check_split("a,b", '\0', (const char *const[]){"a,b", NULL});
  p = ft_strmapi("abcd", up_odd); CHECK_EQ_STR(p, "aBcD");  free(p);
  char buf[] = "xyz";
  ft_striteri(buf, mark);
  CHECK_EQ_STR(buf, "#yz");
}

// fd に書いた内容を pipe 経由で読み戻す。
static void capture(void (*f)(int), char *out, size_t cap) {
  int fds[2];
  if (pipe(fds) != 0) { out[0] = 0; return; }
  f(fds[1]);
  close(fds[1]);
  ssize_t n = read(fds[0], out, cap - 1);
  out[n > 0 ? n : 0] = 0;
  close(fds[0]);
}
static void w_char(int fd) { ft_putchar_fd('Z', fd); }
static void w_str(int fd) { ft_putstr_fd("hello", fd); }
static void w_endl(int fd) { ft_putendl_fd("line", fd); }
static void w_nums(int fd) {
  ft_putnbr_fd(0, fd); ft_putchar_fd(' ', fd);
  ft_putnbr_fd(-42, fd); ft_putchar_fd(' ', fd);
  ft_putnbr_fd(INT_MAX, fd); ft_putchar_fd(' ', fd);
  ft_putnbr_fd(INT_MIN, fd);
}

static void test_put(void) {
  char out[128];
  capture(w_char, out, sizeof out); CHECK_EQ_STR(out, "Z");
  capture(w_str, out, sizeof out);  CHECK_EQ_STR(out, "hello");
  capture(w_endl, out, sizeof out); CHECK_EQ_STR(out, "line\n");
  capture(w_nums, out, sizeof out); CHECK_EQ_STR(out, "0 -42 2147483647 -2147483648");
}

static int deleted;
static void del_count(void *p) { deleted++; free(p); }
static void *dup_int_or_fail(void *p) {
  int v = *(int *)p;
  if (v == 3) return NULL;  // 3 のときだけ失敗させる
  int *q = malloc(sizeof *q);
  if (q) *q = v * 10;
  return q;
}
static int sum;
static void add(void *p) { sum += *(int *)p; }

static int *boxed(int v) {
  int *p = malloc(sizeof *p);
  if (p) *p = v;
  return p;
}

static void test_list(void) {
  t_list *lst = NULL;
  CHECK(ft_lstsize(lst) == 0);
  CHECK(ft_lstlast(lst) == NULL);
  for (int i = 1; i <= 4; i++) {
    t_list *n = ft_lstnew(boxed(i));
    CHECK(n != NULL);
    if (!n) return;
    CHECK(n->next == NULL);
    ft_lstadd_back(&lst, n);  // 1 2 3 4
  }
  t_list *head = ft_lstnew(boxed(0));
  if (!head) { CHECK(head != NULL); return; }
  ft_lstadd_front(&lst, head);  // 0 1 2 3 4
  CHECK(lst == head);
  CHECK(ft_lstsize(lst) == 5);
  CHECK(*(int *)ft_lstlast(lst)->content == 4);
  sum = 0;
  ft_lstiter(lst, add);
  CHECK(sum == 10);

  deleted = 0;
  CHECK(ft_lstmap(lst, dup_int_or_fail, del_count) == NULL);  // 3 で失敗 → 作りかけを解放
  CHECK(deleted == 3);  // 0・1・2 の 3 つを解放した

  t_list *second = lst->next;
  lst->next = second->next;
  deleted = 0;
  ft_lstdelone(second, del_count);
  CHECK(deleted == 1);

  deleted = 0;
  ft_lstclear(&lst, del_count);
  CHECK(lst == NULL);
  CHECK(deleted == 4);
}

int main(int argc, char **argv) {
  struct { const char *name; void (*f)(void); } groups[] = {
      {"ctype", test_ctype}, {"mem", test_mem}, {"str", test_str}, {"conv", test_conv},
      {"gen", test_gen},     {"put", test_put}, {"list", test_list},
  };
  for (size_t g = 0; g < sizeof groups / sizeof *groups; g++) {
    int run = argc == 1;
    for (int i = 1; i < argc; i++) run |= strcmp(argv[i], groups[g].name) == 0;
    if (!run) continue;
    int before = check_failed;
    groups[g].f();
    printf("[%s] %s\n", check_failed == before ? " OK " : "FAIL", groups[g].name);
  }
  return check_report("p01-libft");
}
