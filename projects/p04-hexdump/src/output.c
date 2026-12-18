// 読む順番 2/5（全体の順番と依存は docs/hexdump_basics.md の「読む順番」）
//   前に読む: src/hexdump.h
//   次に読む: src/format.c
//   このファイルが使う: p01-libft の ft_memcpy
//   このファイルを使う: src/format.c（output_bytes）、src/dump.c（output_init・output_flush）
//
// 出力をためて、まとめて write(1) する。p02-ft_printf の out.c と同じ考え方（あちらは ft_printf の中だけで使う作り）。
#include <unistd.h>

#include "hexdump.h"
#include "libft.h"

void output_init(t_output *out) {
  // 空の状態にする。buf の中身は len が 0 なので読まれない。
  out->len = 0;
  out->failed = 0;
}

void output_flush(t_output *out) {
  // buf にたまった len バイトを、全部書けるまで write(1) する。
  //
  // 以下の行ごとの例: buf に 158 バイト（2 行分）がたまっている

  // 書き始める位置と、残りのバイト数。
  const char *pos = out->buf;
  size_t left = out->len;

  while (left > 0 && !out->failed) {
    // 標準出力（fd 1）へ。ここで処理がカーネルに移る。戻り値は書けたバイト数（158 より少ないこともある）。
    // 出力の先が pipe で、読み手が先に終了していると、write は SIGPIPE で このプロセスを止める
    // （シグナルの既定の動作。`ft_hexdump big | head` で起きる。SUBJECT.md の問い 5、02-8 で扱う）。
    ssize_t written = write(1, pos, left);

    // −1（エラー）か 0 なら、以後は書かない。
    if (written <= 0) {
      out->failed = 1;
      break;
    }

    // 書けた分だけ進める。1 回目で 158 → left = 0
    pos += written;
    left -= (size_t)written;
  }

  // buf を空にする。
  out->len = 0;
}

void output_bytes(t_output *out, const char *bytes, size_t len) {
  // bytes から len バイトを buf に足す。入りきらなければ、先に buf を書き出して空ける。
  //
  // 以下の行ごとの例: buf に 65500 バイトたまっているところへ、79 バイトの 1 行を足す

  // 失敗した後は何もしない。
  if (out->failed) return;

  // 空きが足りなければ、先に書き出す。65536 − 65500 = 36 < 79 → output_flush で len = 0
  if (OUT_SIZE - out->len < len) output_flush(out);

  // 1 行は 79 バイトなので、空の buf には必ず入る（OUT_SIZE より長い len は来ない）。
  // buf の len 番目から 79 バイトを写す。len = 0 → 79
  ft_memcpy(out->buf + out->len, bytes, len);
  out->len += len;
}
