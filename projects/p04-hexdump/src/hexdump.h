// 読む順番 1/5（全体の順番と依存は docs/hexdump_basics.md の「読む順番」）
//   前に読む: docs/hexdump_basics.md
//   次に読む: src/output.c
//   このファイルが使う: なし
//   このファイルを使う: src/ の全ファイル
//
// p04-hexdump の型と関数の宣言。
#ifndef HEXDUMP_H
#define HEXDUMP_H

#include <stddef.h>

// ---- 出力（output.c） ----
//
// 整形した文字をいったん buf にため、一杯になったときと最後にまとめて write(1) する。
// 1 行（79 バイト）ごとに write すると、100 MB の入力で約 650 万回のシステムコールになる（SUBJECT.md の問い 4）。
// 64 KiB ずつなら約 8000 回。
#define OUT_SIZE 65536

typedef struct s_output {
  char buf[OUT_SIZE];
  size_t len;   // buf にたまっている、まだ write していないバイト数
  int failed;   // write が失敗したら 1（以後は書かない）
} t_output;

void output_init(t_output *out);
void output_bytes(t_output *out, const char *bytes, size_t len);
void output_flush(t_output *out);

// ---- 1 行の整形（format.c） ----
void format_line(t_output *out, unsigned long long offset, const unsigned char *bytes, size_t count);
void format_offset(t_output *out, unsigned long long offset);

// ---- 16 バイトずつの組み立てと省略（dump.c） ----
//
// 入力は、ファイルの区切りに関係なく 1 本のバイトの列として扱う。16 バイトたまるたびに 1 行にする。
//
//   例: 3 つのファイル "0123456789abcdef"（16）・"0123456789abcdefg"（17）・"A"（1）
//
//   入力の列   0123456789abcdef 0123456789abcdef g A
//   行         <---- 行 0 ----> <---- 行 1 ----> <行 2（2 バイト）>
//                                                ^ 2 つ目のファイルの最後と 3 つ目のファイルが 1 行に入る
//
//   line:      組み立て中の行（最大 16 バイト）
//   line_len:  line にたまったバイト数
//   prev:      直前に出した（または省略した）行の 16 バイト（同じ行が続くかを比べるため）
//   have_prev: prev に中身があれば 1
//   squeezing: "*" を書いた後、同じ行が続いている間は 1（"*" を 1 回だけ書くため）
//   offset:    次の行の先頭が、入力の何バイト目か
typedef struct s_dump {
  unsigned char line[16];
  size_t line_len;
  unsigned char prev[16];
  int have_prev;
  int squeezing;
  unsigned long long offset;
  t_output out;
} t_dump;

void dump_init(t_dump *dump);
void dump_feed(t_dump *dump, const unsigned char *bytes, size_t len);
void dump_finish(t_dump *dump);

#endif
