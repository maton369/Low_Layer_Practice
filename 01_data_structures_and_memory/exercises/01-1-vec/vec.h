// 01-1 Build: int64_t の動的配列（C）。設計は 01_data_structures_and_memory/DESIGN.md の 01-1。
//
// 所有権: struct vec は data の領域を所有する。vec_free で解放する。構造体をコピーすると 2 つが同じ領域を
// 指すので、コピーしない（C++ の RAII・Rust の所有権が型で防ぐことを、C では規約で守る）。
// ポインタの寿命: 容量を増やす操作（vec_reserve・vec_push）は data を別の領域に移しうる。
// それ以前に取った &data[i] は無効になる（C++ の iterator invalidation と同じ）。
#ifndef VEC_H
#define VEC_H

#include <stddef.h>
#include <stdint.h>

struct vec {
  int64_t *data;  // cap == 0 なら NULL
  size_t len;     // 不変条件: len <= cap
  size_t cap;
};

#define VEC_INIT {NULL, 0, 0}

// 戻り値: 0 = 成功、-1 = 失敗（要素数の計算が size_t をあふれる、またはメモリ不足）。
// 失敗したとき v は変わらない（既存の要素は失われない）。
int vec_reserve(struct vec *v, size_t additional);  // len + additional 個まで再確保なしで入るようにする
int vec_push(struct vec *v, int64_t x);             // 容量が足りなければ 2 倍に伸ばす（最小 4）

// 事前条件: i < v->len（範囲外は呼び出し側の誤り。assert で止める）。
int64_t vec_get(const struct vec *v, size_t i);

void vec_free(struct vec *v);  // 解放して VEC_INIT の状態に戻す。2 回呼んでもよい

#endif
