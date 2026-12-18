// テスト用の子: 決まったシステムコールをして、3 で終わる。ft_strace と strace の出力を比べる。
#define _GNU_SOURCE
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

int main(void) {
  char buffer[128];
  if (write(1, "hello\n", 6) != 6) return 1;
  // 失敗する open（ENOENT）を 2 回
  open("/nonexistent/x", O_RDONLY);
  open("/nonexistent/y", O_RDONLY | O_CLOEXEC);
  // 作って書いて閉じる。40 バイトの書き込みは、32 バイトで切られて "..." が付く
  int fd = open("data.txt", O_WRONLY | O_CREAT | O_TRUNC, 0640);
  memset(buffer, 'a', 40);
  if (write(fd, buffer, 40) != 40) return 1;
  close(fd);
  // 読む（出力のバッファ）
  fd = open("data.txt", O_RDONLY);
  if (read(fd, buffer, sizeof buffer) != 40) return 1;
  close(fd);
  // 表示できない文字の書き方
  if (write(1, "\t\001\177\"\\0end\n", 11) != 11) return 1;
  unlink("data.txt");
  return 3;
}
