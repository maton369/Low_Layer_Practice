// 不具合 5: fd の閉じ忘れ。たくさんのファイルを開くと、上限で開けなくなる（EMFILE）。調べる道具: /proc、lsof。
// -DFIXED で直した版になる。
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int first_byte(const char *path) {
  // ファイルの先頭の 1 バイトを返す。開けなければ −1。

  // 開く。成功すると、まだ使っていない一番小さい番号の fd が返る。
  int fd = open(path, O_RDONLY);
  if (fd < 0) return -1;

  // 1 バイト読む。
  unsigned char c;
  ssize_t got = read(fd, &c, 1);

  // 読めなかったら −1 を返す。不具合のある版は、ここでも、成功したときも close しない。
#ifdef FIXED
  close(fd);
#endif
  return got == 1 ? c : -1;
}

int main(void) {
  // 同じファイルを 100 回読む。上限（ulimit -n）が 32 なら、0・1・2 を除いて 29 回目までしか開けない。
  for (int i = 1; i <= 100; i++) {
    if (first_byte("/etc/hostname") < 0) {
      printf("%d 回目で失敗: %s\n", i, strerror(errno));
      // 調べるために止まって待つ（この間に /proc と lsof で中を見る）
      sleep(3);
      return 1;
    }
  }
  printf("100 回とも読めた\n");
  return 0;
}
