// 読む順番: docs/tcp_basics.md の 6 節から。run_observe.sh が使う（観測用。CS144 の解答は含まない）
//
// 1 つのプロセスの中で、127.0.0.1:9000 に待つ側と、つなぐ側を作り、つなぐ側は "hello" を書いて書く向きを閉じる
// （shutdown(SHUT_WR) → FIN）。待つ側は読み終えて閉じる。tcpdump で、SYN・データ・FIN が番号をいくつ使うかを見る。
//
//   引数 "zero": 待つ側は受信のバッファを小さくして、読まずに 3 秒待つ。つなぐ側は書けるだけ書く
//                （受け取る側の窓が 0 になり、送る側が窓の探りを送るのを見る）
#define _DEFAULT_SOURCE
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void die(const char* what) {
  perror(what);
  _exit(1);
}

int main(int argc, char** argv) {
  const int zero_window = argc > 1 && strcmp(argv[1], "zero") == 0;
  struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(9000)};
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

  int listener = socket(AF_INET, SOCK_STREAM, 0);
  int one = 1;
  setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  if (zero_window) {
    // 受信のバッファは listen の前に決める（接続の窓の大きさは、SYN を返すときに決まるため【推測】）
    int small = 4096;
    setsockopt(listener, SOL_SOCKET, SO_RCVBUF, &small, sizeof small);
  }
  if (bind(listener, (struct sockaddr*)&addr, sizeof addr) < 0) die("bind");
  if (listen(listener, 1) < 0) die("listen");

  int client = socket(AF_INET, SOCK_STREAM, 0);
  if (connect(client, (struct sockaddr*)&addr, sizeof addr) < 0) die("connect");
  int server = accept(listener, NULL, NULL);
  if (server < 0) die("accept");

  if (!zero_window) {
    if (write(client, "hello", 5) != 5) die("write");
    shutdown(client, SHUT_WR);  // 書く向きだけ閉じる → FIN（番号を 1 つ使う）
    char buf[16];
    ssize_t n, total = 0;
    while ((n = read(server, buf, sizeof buf)) > 0) total += n;  // 0 が返る = FIN まで受け取った
    printf("待つ側が受け取ったバイト: %zd\n", total);
    close(server);
    close(client);
    return 0;
  }

  // 窓が 0 になるまで書く（送る側のバッファも一杯になると、EAGAIN で止まる）
  fcntl(client, F_SETFL, O_NONBLOCK);
  static char chunk[65536];
  long sent = 0;
  for (;;) {
    ssize_t n = write(client, chunk, sizeof chunk);
    if (n <= 0) break;
    sent += n;
  }
  printf("書けたバイト（送る側のバッファに入った分を含む）: %ld\n", sent);
  sleep(3);  // 待つ側は読まない。この間に、送る側は窓の探りを送る
  close(server);
  close(client);
  return 0;
}
