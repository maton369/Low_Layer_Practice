// 応答を待たずにビットを送り続けるクライアント（観測用。わざと誤った作り）。
// 間に usleep(gap) マイクロ秒だけ空ける。gap を小さくすると、同じシグナルがまとめられてビットを取りこぼす（SUBJECT.md の問い 1）。
// 使い方: client_noack <server pid> <文字列> <gap>
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void pause_us(long us) {
  struct timespec t = {0, us * 1000};
  nanosleep(&t, NULL);
}

int main(int argc, char **argv) {
  if (argc != 4) return 1;
  pid_t server = (pid_t)atoi(argv[1]);
  long gap = atol(argv[3]);
  signal(SIGUSR1, SIG_IGN);  // サーバーの応答は無視する
  const unsigned char *msg = (const unsigned char *)argv[2];
  size_t len = strlen(argv[2]);
  for (size_t i = 0; i <= len; i++)  // 最後の 0x00 も送る
    for (int bit = 7; bit >= 0; bit--) {
      kill(server, ((msg[i] >> bit) & 1) ? SIGUSR2 : SIGUSR1);
      if (gap > 0) pause_us(gap);
    }
  return 0;
}
