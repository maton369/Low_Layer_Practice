// 読む順番 2/3（全体の順番と依存は docs/read_basics.md の「読む順番」）
//   前に読む: src/gnl_int.h
//   次に読む: src/get_next_line.c
//   このファイルが使う: p01-libft の ft_memcpy・ft_memmove
//   このファイルを使う: src/get_next_line.c（state_get・state_remove・state_reserve）
//
// fd ごとの持ち越しの状態（t_fdbuf、図は gnl_int.h）を、探す・作る・消す・広げる。
//
// 状態は連結リストでつなぐ。fd の番号を添字にした配列にしないのは、fd が 10 万のように大きいと、
// 使わない番号の分まで大きな配列が要るため（SUBJECT.md の問い 5）。リストなら、開いている fd の数だけで済む。
//
//   states（get_next_line の static 変数）
//   | 番地 -+---> [fd 3 | data … | next -]---> [fd 4 | data … | next = NULL]
#include <stdlib.h>

#include "gnl_int.h"
#include "libft.h"

t_fdbuf *state_get(t_fdbuf **states, int fd) {
  // fd の状態を探す。なければ空の状態を作ってリストの先頭に入れる。確保に失敗したら NULL。
  //
  // 以下の行ごとの例: リストに fd 3 だけがあるところへ fd 4 を探す

  // リストを先頭から辿る。fd 3 は違う → next は NULL → 見つからない
  for (t_fdbuf *node = *states; node != NULL; node = node->next)
    if (node->fd == fd) return node;

  // 新しい状態の箱を確保する（6 つの欄、48 バイト）。
  t_fdbuf *state = malloc(sizeof *state);
  if (state == NULL) return NULL;

  // 空の状態にする。data はまだ確保しない（最初の state_reserve で確保する）。
  //   state  | fd 4 | data NULL | start 0 | len 0 | cap 0 | next ? |
  state->fd = fd;
  state->data = NULL;
  state->start = 0;
  state->len = 0;
  state->cap = 0;

  // リストの先頭に入れる（p01 の ft_lstadd_front と同じ 2 行）。
  //   states ---> [fd 4] ---> [fd 3] ---> NULL
  state->next = *states;
  *states = state;
  return state;
}

void state_remove(t_fdbuf **states, int fd) {
  // fd の状態をリストから外し、data と状態の箱を free する。EOF・エラーのときに呼ぶ。
  //
  // 以下の行ごとの例: states ---> [fd 4] ---> [fd 3] ---> NULL から fd 3 を消す

  // link は「次の状態の番地が入っている箱」の番地。最初は states（先頭の番地が入っている箱）。
  // 箱の番地を持って辿ると、先頭を消すときも途中を消すときも、同じ 1 行（*link = dead->next）でつなぎ直せる。
  //   link = &states          *link = fd 4 の状態   違う → link = &(fd 4 の next)
  //   link = &(fd 4 の next)  *link = fd 3 の状態   一致 → 止まる
  t_fdbuf **link = states;
  while (*link != NULL && (*link)->fd != fd) link = &(*link)->next;

  // 見つからなければ何もしない。
  if (*link == NULL) return;

  // 消す状態を覚え、その前の箱（fd 4 の next）を、消す状態の次（NULL）につなぎ直す。
  //   states ---> [fd 4] ---> NULL       [fd 3]（もうリストにない）
  t_fdbuf *dead = *link;
  *link = dead->next;

  // 持ち越しの箱と、状態の箱を返す。data が NULL でも free(NULL) は何もしない。
  free(dead->data);
  free(dead);
}

int state_reserve(t_fdbuf *state, size_t room) {
  // data の終わり（len）から後ろに、room 個の空いた箱があるようにする。できたら 1、確保に失敗したら 0。
  // 1. 足りていれば何もしない  2. 返し終えた前の部分を詰めて空ける  3. それでも足りなければ 2 倍ずつ伸ばす
  //
  // 以下の行ごとの例: 3 つの場合
  //   A: cap 64、start 3、len 4、room 4（足りている）
  //   B: cap 8、start 6、len 8、room 4（詰めれば足りる）
  //   C: 最初の呼び出し、cap 0、room 4（新しく確保する）

  // 1. 空きは cap − len。A は 64 − 4 = 60 >= 4 → 何もしない
  if (state->cap - state->len >= room) return 1;

  // 2. 返し終えた部分（data[0]〜data[start − 1]）があれば、持ち越しを先頭へ詰める。
  //   B の前   | x | x | x | x | x | x | 'g' | 'h' |    start 6、len 8
  //   B の後   | 'g' | 'h' | ? | ? | ? | ? | ? | ? |    start 0、len 2 → 空き 6 >= 4 → 終わり
  // 重なる範囲のコピーなので memcpy ではなく memmove（p01 の mem.c）。
  if (state->start > 0) {
    ft_memmove(state->data, state->data + state->start, state->len - state->start);
    state->len -= state->start;
    state->start = 0;
    if (state->cap - state->len >= room) return 1;
  }

  // 3. 必要な箱の数。C は 0 + 4 = 4。len + room があふれて小さくなったら失敗にする（size_t の回り込み）。
  size_t need = state->len + room;
  if (need < state->len) return 0;

  // 新しい箱の数を、64 から 2 倍ずつ need 以上になるまで増やす。C は 64。
  // 2 倍ずつにすると、長い行で何度伸ばしても、写す量の合計が行の長さの数倍で済む（01-1 の動的配列）。
  // 1 回ごとに少しずつ伸ばすと、写す量の合計が行の長さの 2 乗に比例する（SUBJECT.md の問い 4）。
  size_t new_cap = state->cap > 0 ? state->cap : 64;
  while (new_cap < need) new_cap *= 2;

  // 新しい箱を確保する。失敗したら 0（元の data はそのまま。呼び出し側が state_remove で解放する）。
  char *grown = malloc(new_cap);
  if (grown == NULL) return 0;

  // 今の中身（len バイト）を新しい箱へ写し、古い箱を返す。C は len = 0 なので何も写さない。
  ft_memcpy(grown, state->data, state->len);
  free(state->data);

  // 新しい箱に付け替える。
  //   C の後   state  | data = 新しい 64 個の箱 | start 0 | len 0 | cap 64 |
  state->data = grown;
  state->cap = new_cap;
  return 1;
}
