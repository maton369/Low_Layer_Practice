// 契約は vec.h。
#include "vec.h"

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

enum { MIN_CAP = 4 };

int vec_reserve(struct vec *v, size_t additional) {
  if (additional > SIZE_MAX - v->len) return -1;  // len + additional があふれる
  size_t need = v->len + additional;
  if (need <= v->cap) return 0;

  // 2 倍に伸ばすことで、push を n 回したときのコピーの合計が 2n 未満になる（償却 O(1)）。
  // 2 倍があふれる大きさでは need ちょうどにする（その後の確保の検査で拒否されうる）。
  size_t ncap = v->cap <= SIZE_MAX / 2 ? v->cap * 2 : need;
  if (ncap < need) ncap = need;
  if (ncap < MIN_CAP) ncap = MIN_CAP;

  // C のオブジェクトの大きさは PTRDIFF_MAX 以下でないと、ポインタの差が表せない。
  // 要素数 × 大きさのあふれも同じ比較で弾く。
  if (ncap > (size_t)PTRDIFF_MAX / sizeof *v->data) return -1;
  int64_t *p = realloc(v->data, ncap * sizeof *p);
  if (p == NULL) return -1;  // realloc が失敗しても元の領域はそのまま（v は変わらない）
  v->data = p;
  v->cap = ncap;
  return 0;
}

int vec_push(struct vec *v, int64_t x) {
  if (v->len == v->cap && vec_reserve(v, 1) != 0) return -1;
  v->data[v->len++] = x;
  return 0;
}

int64_t vec_get(const struct vec *v, size_t i) {
  assert(i < v->len);
  return v->data[i];
}

void vec_free(struct vec *v) {
  free(v->data);
  *v = (struct vec)VEC_INIT;
}
