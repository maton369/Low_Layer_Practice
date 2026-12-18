// 読む順番 2/5（全体の順番と依存は docs/varargs_basics.md の「読む順番」）
//   前に読む: src/ft_printf_int.h
//   次に読む: src/spec.c
//   このファイルが使う: p01-libft の ft_memcpy・ft_memset
//   このファイルを使う: src/conv.c（out_bytes・out_repeat）、src/ft_printf.c（out_init・out_bytes・out_finish）
//
// 出力をバッファにためて、まとめて write(2) する。t_out の箱の図は ft_printf_int.h。
#include <limits.h>
#include <unistd.h>

#include "ft_printf_int.h"
#include "libft.h"

void out_init(t_out *out, int fd) {
  // t_out の箱を使い始める状態にする。buf の中身は、len が 0 なので読まれない（初期化しなくてよい）。
  //   out  | fd = 1 | buf = ??? | len = 0 | total = 0 | failed = 0 |
  out->fd = fd;
  out->len = 0;
  out->total = 0;
  out->failed = 0;
}

static void flush(t_out *out) {
  // buf にたまった len バイトを、全部書けるまで write する。書いたら len を 0 に戻す。
  //
  // 以下の行ごとの例: buf に "n=   42!" の 8 バイトがたまっている

  // 書き始める位置（buf の先頭）と、残りのバイト数。
  const char *pos = out->buf;
  size_t left = out->len;

  // 残りがあって、まだ失敗していない間、繰り返す。
  while (left > 0 && !out->failed) {
    // OS に「pos から left バイトを fd へ」と頼む。ここで処理がカーネルに移る（02-1）。
    // 戻り値は実際に書けたバイト数。pipe が一杯などで left より少ないことがある（SUBJECT.md の問い 4）。
    //   1 回目: write(1, buf, 8) → 8
    ssize_t written = write(out->fd, pos, left);

    // −1（エラー）か 0 なら失敗にする。以後は書かない。
    if (written <= 0) {
      out->failed = 1;
      break;
    }

    // 書けた分だけ進める。pos = buf + 8、left = 0 → ループを出る
    pos += written;
    left -= (size_t)written;
  }

  // buf は空になった（失敗したときも、残りは捨てる）。
  out->len = 0;
}

void out_bytes(t_out *out, const char *bytes, size_t len) {
  // bytes から len バイトを出力する。buf に入るだけ入れ、一杯になったら flush する。
  //
  // 以下の行ごとの例: buf に 1020 バイトたまっているところへ、10 バイトの "0123456789" を出す

  // 失敗した後は何もしない（戻り値は −1 に決まっている）。
  if (out->failed) return;

  // 戻り値になる合計を先に足す。1 回の ft_printf の出力が int に入らないほど大きいときの扱いは out_finish。
  out->total += (long)len;

  // 全部を buf に移し終えるまで繰り返す。
  while (len > 0) {
    // buf の空きの箱の数。1024 − 1020 = 4
    size_t room = OUT_BUF_SIZE - out->len;

    // 今回入れるバイト数は、空きと残りの小さいほう。min(4, 10) = 4
    size_t chunk = len < room ? len : room;

    // buf の len 番目の箱から、chunk バイトを写す。
    //   buf[1020]〜buf[1023] = '0' '1' '2' '3'
    ft_memcpy(out->buf + out->len, bytes, chunk);

    // たまった数を増やし、残りを進める。len（buf）= 1024、bytes → "456789"、len（残り）= 6
    out->len += chunk;
    bytes += chunk;
    len -= chunk;

    // buf が一杯になったら書き出す。1024 = 1024 → flush して buf の len は 0。次の周で "456789" を入れる
    if (out->len == OUT_BUF_SIZE) flush(out);
  }
}

void out_repeat(t_out *out, char ch, size_t count) {
  // 同じ文字 ch を count 個出力する（幅の空白や 0 埋めに使う）。
  //
  // 以下の行ごとの例: ch = ' '、count = 3

  // 16 個ずつ並べた箱を作り、それを何回か out_bytes に渡す（1 文字ずつ渡すより呼び出しが少ない）。
  char block[16];
  ft_memset(block, ch, sizeof block);
  //   block  ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' ' '

  // 残りがある間、最大 16 個ずつ出す。count = 3 → 1 回目で 3 個出して終わり
  while (count > 0) {
    size_t chunk = count < sizeof block ? count : sizeof block;
    out_bytes(out, block, chunk);
    count -= chunk;
  }
}

int out_finish(t_out *out) {
  // 残りを書き出し、ft_printf の戻り値を返す。失敗していたら −1。

  // buf に残っている分を書く。
  flush(out);

  // どこかで write が失敗していたら −1。
  if (out->failed) return -1;

  // 書いたバイト数が int に入らなければ、戻り値で表せないので −1 にする（この扱いが glibc と同じかは確かめていない）。
  if (out->total > INT_MAX) return -1;

  // 書いたバイト数を返す。"n=   42!" なら 8。
  return (int)out->total;
}
