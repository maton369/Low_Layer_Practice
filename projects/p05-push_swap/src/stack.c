// 読む順番 2/7（全体の順番と依存は docs/push_swap_basics.md の「読む順番」）
//   前に読む: src/push_swap.h
//   次に読む: src/ops.c
//   このファイルが使う: なし
//   このファイルを使う: src/ops.c（push・pop）、src/sort_small.c・src/sort.c（stack_at）
//
// リングバッファのスタック（図は push_swap.h）。どの関数も O(1)（要素をずらさない）。
// 事前条件: push は size < cap のとき、pop は size > 0 のときだけ呼ぶ（呼び出し側の ops.c が守る）。
#include <stdlib.h>

#include "push_swap.h"

int stack_init(t_stack *s, size_t cap) {
  // cap 個の箱を確保して、空のスタックにする。確保に失敗したら −1。
  s->data = malloc(cap * sizeof *s->data);
  s->cap = cap;
  s->head = 0;
  s->size = 0;
  return s->data == NULL ? -1 : 0;
}

void stack_free(t_stack *s) {
  free(s->data);
  s->data = NULL;
}

int stack_at(const t_stack *s, size_t i) {
  // 上から i 番目の要素。輪なので cap で割った余りで位置を出す。
  //   例: cap 5、head 3、i = 2 → (3 + 2) % 5 = 0 → data[0] = 2
  return s->data[(s->head + i) % s->cap];
}

void stack_push_top(t_stack *s, int value) {
  // 一番上に積む。head を 1 つ戻して（輪なので 0 の前は cap − 1）、そこに入れる。
  //   例: head 3 → 2、data[2] = value。上から value → 3 → 1 → 2
  s->head = (s->head + s->cap - 1) % s->cap;
  s->data[s->head] = value;
  s->size++;
}

int stack_pop_top(t_stack *s) {
  // 一番上を取り出す。head を 1 つ進める。
  //   例: head 3 の 3 を取り出す → head 4。上から 1 → 2
  int value = s->data[s->head];
  s->head = (s->head + 1) % s->cap;
  s->size--;
  return value;
}

void stack_push_bottom(t_stack *s, int value) {
  // 一番下（上から size 番目の位置）に入れる。head は変わらない。
  //   例: head 3、size 3 → 位置 (3 + 3) % 5 = 1 に入れる
  s->data[(s->head + s->size) % s->cap] = value;
  s->size++;
}

int stack_pop_bottom(t_stack *s) {
  // 一番下（上から size − 1 番目）を取り出す。head は変わらない。
  s->size--;
  return s->data[(s->head + s->size) % s->cap];
}
