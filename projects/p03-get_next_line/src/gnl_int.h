// 読む順番 1/3（全体の順番と依存は docs/read_basics.md の「読む順番」）
//   前に読む: docs/read_basics.md
//   次に読む: src/fd_state.c
//   このファイルが使う: なし
//   このファイルを使う: src/fd_state.c、src/get_next_line.c
//
// p03-get_next_line の内部だけで使う型と関数の宣言。公開するのは include/get_next_line.h の get_next_line だけ。
#ifndef GNL_INT_H
#define GNL_INT_H

#include <stddef.h>

// fd ごとの「読んだけれど、まだ行として返していないバイト」（持ち越し）。
// get_next_line の中の static 変数から、fd ごとに 1 つずつ連結リストでつなぐ（p01 の list.c と同じつなぎ方）。
//
//   例: "ab\ncde" を BUFFER_SIZE = 4 で読み、1 行目 "ab\n" を返した後
//
//   data  | 'a' | 'b' | '\n'| 'c' |  ?  |  ?  | … |   cap = 64 個の箱（malloc）
//           0     1     2     3     4     5
//                             ^ start = 3        ^ len = 4
//           <-- 返し終えた -->  <- 持ち越し ->
//
//   fd:    どの fd の状態か
//   data:  持ち越しを入れる箱の列（malloc。足りなくなったら 2 倍に伸ばす）
//   start: まだ返していない部分の先頭の番号
//   len:   data のうち、read で中身を入れた箱の終わり（data[start]〜data[len − 1] が持ち越し）
//   cap:   data の箱の数
//   next:  次の fd の状態（最後は NULL）
typedef struct s_fdbuf {
  int fd;
  char *data;
  size_t start;
  size_t len;
  size_t cap;
  struct s_fdbuf *next;
} t_fdbuf;

t_fdbuf *state_get(t_fdbuf **states, int fd);
void state_remove(t_fdbuf **states, int fd);
int state_reserve(t_fdbuf *state, size_t room);

#endif
