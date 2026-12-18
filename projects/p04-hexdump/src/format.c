// 読む順番 3/5（全体の順番と依存は docs/hexdump_basics.md の「読む順番」）
//   前に読む: src/output.c
//   次に読む: src/dump.c
//   このファイルが使う: src/output.c の output_bytes
//   このファイルを使う: src/dump.c（format_line・format_offset）
//
// 1 行を hexdump -C の形に整形する。
//
//   例: 16 バイト "hello\n\tworld" 00 7f 80 ff（オフセット 0）
//
//   00000000  68 65 6c 6c 6f 0a 09 77  6f 72 6c 64 00 7f 80 ff  |hello..world....|
//   ^^^^^^^^  ^^^^^^^^^^^^^^^^^^^^^^^  ^^^^^^^^^^^^^^^^^^^^^^^   ^^^^^^^^^^^^^^^^
//   オフセット 前の 8 バイト             後ろの 8 バイト              表示できる文字（できなければ '.'）
//
//   文字の位置（0 から数える）: オフセット 0〜7、空白 8〜9、バイト k の 16 進は 10 + 3k（k >= 8 なら + 1）、
//   " |" は 59〜60、文字は 61〜76、"|" は 77、改行は 78。合わせて 79 バイト。
#include "hexdump.h"

static const char HEX[] = "0123456789abcdef";

static void put_hex(char *dst, unsigned long long value, int digits) {
  // value を digits 桁の 16 進で dst に書く（足りない桁は 0）。
  //
  // 以下の行ごとの例: value = 0x11、digits = 8

  // 下の桁から、dst の後ろの箱へ詰める。16 進の 1 桁は 4 ビット。
  //   i = 7   0x11 & 0xf = 1 → dst[7] = '1'   value = 0x1
  //   i = 6   0x1 & 0xf = 1  → dst[6] = '1'   value = 0
  //   i = 5〜0                → '0'
  //   dst = "00000011"
  for (int i = digits - 1; i >= 0; i--) {
    dst[i] = HEX[value & 0xf];
    value >>= 4;
  }
}

void format_line(t_output *out, unsigned long long offset, const unsigned char *bytes, size_t count) {
  // count（1〜16）バイトを 1 行に整形して出力する。16 バイトに足りない分は空白で埋める。
  //
  // 以下の行ごとの例: 上の "hello\n\tworld" 00 7f 80 ff（count 16、offset 0）

  // 1 行分（79 バイト）の箱。まず全部を空白にしておくと、足りないバイトの位置は空白のまま残る。
  char text[79];
  for (size_t i = 0; i < sizeof text; i++) text[i] = ' ';

  // 0〜7 番目: オフセットを 8 桁の 16 進で。"00000000"
  // （8 桁を超えるオフセット（4 GiB 以上）の形は確かめていない。下の 8 桁だけを書く）
  put_hex(text, offset, 8);

  // 各バイトの 16 進と文字。
  //   k = 0   0x68  text[10] = '6'、text[11] = '8'    文字 'h'
  //   k = 5   0x0a  text[25] = '0'、text[26] = 'a'    文字 '.'（改行は表示できない）
  //   k = 8   0x6f  text[35] = '6'、text[36] = 'f'    （8 バイト目からは 1 つ右へずれる）
  //   k = 14  0x80  text[53] = '8'、text[54] = '0'    文字 '.'（0x7f 以上は表示できない）
  for (size_t k = 0; k < count; k++) {
    // 16 進の位置。前の 8 バイトと後ろの 8 バイトの間に、空白が 1 つ多く入る。
    size_t pos = 10 + 3 * k + (k >= 8 ? 1 : 0);

    // 1 バイトは 16 進で 2 桁。上の 4 ビットと下の 4 ビット。0x68 → '6' と '8'
    text[pos] = HEX[bytes[k] >> 4];
    text[pos + 1] = HEX[bytes[k] & 0xf];

    // 表示できる文字（空白 0x20 〜 '~' 0x7e）ならそのまま、それ以外は '.'。
    // bytes は unsigned char なので 0x80 は 128（char だと −128 になり、範囲の判定を間違えうる。SUBJECT.md の問い 3）。
    text[61 + k] = (bytes[k] >= 0x20 && bytes[k] <= 0x7e) ? (char)bytes[k] : '.';
  }

  // " |" と、文字の後ろの "|" と改行。文字の後ろの "|" は、文字の数（count）の直後に置く。
  //   count 16 → text[77] = '|'、text[78] = '\n'（79 バイト）
  //   count 1  → text[62] = '|'、text[63] = '\n'（64 バイト。"|g|" のように短くなる）
  text[59] = ' ';
  text[60] = '|';
  text[61 + count] = '|';
  text[62 + count] = '\n';

  // 改行までを出力する。
  output_bytes(out, text, 63 + count);
}

void format_offset(t_output *out, unsigned long long offset) {
  // 全体の長さを、オフセットと同じ 8 桁の 16 進で 1 行に書く。17 バイトなら "00000011\n"。
  char text[9];
  put_hex(text, offset, 8);
  text[8] = '\n';
  output_bytes(out, text, sizeof text);
}
