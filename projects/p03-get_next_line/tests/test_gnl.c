// p03-get_next_line のテスト。内容を決めたファイル（pipe）を作り、get_next_line の結果をテスト側で分けた行と比べる。
// 使い方: ./test_gnl [basic|edge|multi]（省略するとすべて）
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../common/check.h"
#include "get_next_line.h"

// content を書いた一時ファイルを開いて fd を返す。
static int file_with(const char *content, size_t len) {
  char path[] = "/tmp/gnl_test_XXXXXX";
  int fd = mkstemp(path);
  if (fd < 0) abort();
  unlink(path);  // 閉じたら消える
  if (len && write(fd, content, len) != (ssize_t)len) abort();
  lseek(fd, 0, SEEK_SET);
  return fd;
}

// content をテスト側で行に分けて、get_next_line の結果と順に比べる。最後は NULL。
static void expect_lines(const char *label, const char *content, size_t len) {
  int fd = file_with(content, len);
  size_t pos = 0;
  int line_no = 0;
  while (pos < len) {
    const char *nl = memchr(content + pos, '\n', len - pos);
    size_t end = nl ? (size_t)(nl - content) + 1 : len;
    char *got = get_next_line(fd);
    check_total++;
    if (!got || strlen(got) != end - pos || memcmp(got, content + pos, end - pos) != 0) {
      check_failed++;
      fprintf(stderr, "  FAIL %s: line %d: got [%s]\n", label, line_no, got ? got : "(null)");
      free(got);
      close(fd);
      return;
    }
    free(got);
    pos = end;
    line_no++;
  }
  char *last = get_next_line(fd);
  check_total++;
  if (last) {
    check_failed++;
    fprintf(stderr, "  FAIL %s: expected NULL at EOF, got [%s]\n", label, last);
    free(last);
  }
  close(fd);
}

static void test_basic(void) {
  expect_lines("1 行", "hello\n", 6);
  expect_lines("複数行", "a\nbb\nccc\n", 9);
  expect_lines("最後に改行なし", "one\ntwo", 7);
  expect_lines("改行だけ", "\n\n\n", 3);
  expect_lines("空のファイル", "", 0);
}

static void test_edge(void) {
  // BUFFER_SIZE より長い行・ちょうどの行
  char big[100000];
  for (size_t i = 0; i < sizeof big; i++) big[i] = (i % 1000 == 999) ? '\n' : (char)('a' + i % 26);
  expect_lines("長い行（1000 バイトごとの改行）", big, sizeof big);
  memset(big, 'x', sizeof big);
  expect_lines("改行のない 10 万バイト", big, sizeof big);
  // 不正な fd
  CHECK(get_next_line(-1) == NULL);
  CHECK(get_next_line(12345) == NULL);
  // pipe（lseek できない）: 書き手が少しずつ書いても行を正しく組み立てる
  int fds[2];
  if (pipe(fds) != 0) abort();
  if (write(fds[1], "par", 3) != 3 || write(fds[1], "tial\nrest", 9) != 9) abort();
  close(fds[1]);
  char *a = get_next_line(fds[0]), *b = get_next_line(fds[0]), *c = get_next_line(fds[0]);
  CHECK_EQ_STR(a, "partial\n");
  CHECK_EQ_STR(b, "rest");
  CHECK(c == NULL);
  free(a), free(b), free(c);
  close(fds[0]);
}

static void test_multi(void) {
  // 発展: 2 つの fd を交互に読む
  int f1 = file_with("1a\n1b\n1c\n", 9), f2 = file_with("2a\n2b\n", 6);
  const char *want[] = {"1a\n", "2a\n", "1b\n", "2b\n", "1c\n", NULL};
  int fds[] = {f1, f2, f1, f2, f1, f2};
  for (int i = 0; i < 6; i++) {
    char *got = get_next_line(fds[i]);
    CHECK_EQ_STR(got, want[i]);
    free(got);
  }
  char *end = get_next_line(f1);
  CHECK(end == NULL);
  free(end);
  close(f1), close(f2);
}

int main(int argc, char **argv) {
  struct { const char *name; void (*f)(void); } groups[] = {{"basic", test_basic}, {"edge", test_edge}, {"multi", test_multi}};
  printf("BUFFER_SIZE=%d\n", BUFFER_SIZE);
  for (size_t g = 0; g < sizeof groups / sizeof *groups; g++) {
    int run = argc == 1;
    for (int i = 1; i < argc; i++) run |= strcmp(argv[i], groups[g].name) == 0;
    if (!run) continue;
    int before = check_failed;
    groups[g].f();
    printf("[%s] %s\n", check_failed == before ? " OK " : "FAIL", groups[g].name);
  }
  return check_report("p03-get_next_line");
}
