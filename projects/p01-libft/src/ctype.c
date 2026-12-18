// 読む順番 1/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: docs/memory_basics.md
//   次に読む: src/mem.c
//   このファイルが使う: なし（ほかのファイルの関数を呼ばない）
//   このファイルを使う: conv.c（ft_atoi が ft_isdigit を呼ぶ）
//
// p01-libft: 文字の分類と大文字・小文字の変換。契約は include/libft.h、仕様は SUBJECT.md。
//
// 引数の c は int で、unsigned char の値（0〜255）か EOF（-1）が来る。
// 「C」ロケールだけを扱うので、判定は ASCII の表の範囲の比較だけで決まる。
// 文字は箱の中の数にすぎない。'A' と書いても、箱に入るのは 0x41（65）という数。
//
//   10 進      16 進     文字           isprint  isdigit  isalpha  isascii
//   -1         EOF       （ファイル末尾） x        x        x        x
//   0〜31      00〜1f    制御文字         x        x        x        o
//   32         20        ' '（空白）      o        x        x        o
//   33〜47     21〜2f    ! " # … /        o        x        x        o
//   48〜57     30〜39    '0'〜'9'         o        o        x        o
//   58〜64     3a〜40    : ; < = > ? @    o        x        x        o
//   65〜90     41〜5a    'A'〜'Z'         o        x        o        o
//   91〜96     5b〜60    [ \ ] ^ _ `      o        x        x        o
//   97〜122    61〜7a    'a'〜'z'         o        x        o        o
//   123〜126   7b〜7e    { | } ~          o        x        x        o
//   127        7f        DEL（制御文字）  x        x        x        o
//   128〜255   80〜ff    ASCII の外       x        x        x        x
//
// 標準の is* は「真なら 0 以外」を返す（1 とは限らない）。ここでは 1 を返す。
#include "libft.h"

int ft_isalpha(int c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

int ft_isdigit(int c) { return c >= '0' && c <= '9'; }

int ft_isalnum(int c) { return ft_isalpha(c) || ft_isdigit(c); }

int ft_isascii(int c) { return c >= 0 && c <= 127; }

int ft_isprint(int c) { return c >= 32 && c <= 126; }

int ft_toupper(int c) {
  // 大文字と小文字は、ちょうど 32（0x20）離れている。2 進数で見ると、ビット 5 だけが違う。
  //
  //   'a' = 0x61 = 0110 0001
  //   'A' = 0x41 = 0100 0001
  //                  ^ ビット 5（0x20）
  //
  // 'a'〜'z' のときだけ 32 を引く。それ以外（数字・記号・EOF・128 以上）はそのまま返す。
  return (c >= 'a' && c <= 'z') ? c - ('a' - 'A') : c;
}

int ft_tolower(int c) {
  // ft_toupper の逆。'A'〜'Z' のときだけ 32 を足す。
  return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}
