// 読む順番 4/5（全体の順番と依存は docs/hexdump_basics.md の「読む順番」）
//   前に読む: src/format.c
//   次に読む: src/main.c
//   このファイルが使う: src/format.c（format_line・format_offset）、src/output.c（output_init・output_flush）、
//                       p01-libft の ft_memcmp・ft_memcpy
//   このファイルを使う: src/main.c（dump_init・dump_feed・dump_finish）
//
// 入力のバイトを 16 バイトずつの行にまとめ、同じ行が続けば "*" 1 行にまとめる。t_dump の図は hexdump.h。
//
//   例: 0 が 48 バイト（3 行とも同じ）
//
//   行 0（オフセット 0x00）   ふつうに書く         00000000  00 00 … 00  |................|
//   行 1（オフセット 0x10）   行 0 と同じ → "*"     *
//   行 2（オフセット 0x20）   行 1 と同じ → 何も書かない（"*" は 1 回だけ）
//   終わり                    長さ 0x30 を書く      00000030
#include "hexdump.h"
#include "libft.h"

void dump_init(t_dump *dump) {
  // 何も読んでいない状態にする。
  dump->line_len = 0;
  dump->have_prev = 0;
  dump->squeezing = 0;
  dump->offset = 0;
  output_init(&dump->out);
}

static void emit_line(t_dump *dump, size_t count) {
  // line の count バイトを 1 行として出す（同じ行の繰り返しなら省略する）。offset を count だけ進める。
  //
  // 以下の行ごとの例: 0 が 48 バイト。行 0・行 1・行 2 の 3 回呼ばれる

  // 直前の行と同じ 16 バイトか。16 バイトに足りない最後の行は、比べない（必ず書く）。
  //   行 0: have_prev = 0 → 違う扱い
  //   行 1: prev（行 0）と同じ → same = 1
  //   行 2: prev（行 1）と同じ → same = 1
  int same = dump->have_prev && count == 16 && ft_memcmp(dump->line, dump->prev, 16) == 0;

  if (same) {
    // 同じ行が続き始めたときだけ "*" を書く。続いている間は何も書かない。
    //   行 1: squeezing = 0 → "*" を書いて squeezing = 1
    //   行 2: squeezing = 1 → 何も書かない
    if (!dump->squeezing) output_bytes(&dump->out, "*\n", 2);
    dump->squeezing = 1;
  } else {
    // 違う行は、ふつうに書く。繰り返しは途切れたので squeezing を 0 に戻す。
    //   行 0: "00000000  00 00 … |................|"
    format_line(&dump->out, dump->offset, dump->line, count);
    dump->squeezing = 0;
  }

  // 次の行と比べるために、今の行を prev に写す（省略した行も写す。中身は同じ）。
  ft_memcpy(dump->prev, dump->line, count);
  dump->have_prev = 1;

  // 次の行の先頭のオフセット。0 → 16 → 32 → 48
  dump->offset += count;
}

void dump_feed(t_dump *dump, const unsigned char *bytes, size_t len) {
  // 読んだ len バイトを、行の箱（line）に順に入れ、16 バイトたまるたびに 1 行にする。
  // 呼ばれるたびの len（read が返した数）が 16 の倍数でなくても、line に途中まで残して次の呼び出しで続ける。
  //
  // 以下の行ごとの例: line に "0123456789abcdef" の後の "g" はまだなく、2 つ目のファイルから 17 バイト
  //   "0123456789abcdefg" が来た（1 つ目のファイルの 16 バイトは、すでに 1 行として出し終えている）

  for (size_t i = 0; i < len; i++) {
    // 1 バイトを行の箱の続きに入れる。
    dump->line[dump->line_len++] = bytes[i];

    // 16 バイトたまったら 1 行にして、箱を空にする。
    //   i = 15 で line_len = 16 → 行 1 を出す → line_len = 0
    //   i = 16 の 'g' は、新しい行の 1 バイト目として残る（line_len = 1）。3 つ目のファイルの "A" がその続きに入る
    if (dump->line_len == 16) {
      emit_line(dump, 16);
      dump->line_len = 0;
    }
  }
}

void dump_finish(t_dump *dump) {
  // 入力の終わり。途中まで入った最後の行を書き、全体の長さを書き、出力を書き出す。
  //
  // 以下の行ごとの例: 3 つのファイル（16 + 17 + 1 = 34 バイト）を読み終えた。line に "gA" の 2 バイトが残っている

  // 残りがあれば、短い行として書く。"00000020  67 41 … |gA|"
  if (dump->line_len > 0) emit_line(dump, dump->line_len);

  // 1 バイトでも読んでいれば、全体の長さを書く。34 = 0x22 → "00000022"。空の入力では何も書かない。
  if (dump->offset > 0) format_offset(&dump->out, dump->offset);

  // たまっている出力を write する。
  output_flush(&dump->out);
}
