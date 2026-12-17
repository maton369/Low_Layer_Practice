// 01-7 Build: 固定長オブジェクトのプールと、まとめて捨てるアリーナ（C）。
// 設計は 01_data_structures_and_memory/DESIGN.md の 01-7。
//
// どちらも、汎用の malloc が毎回行う「大きさに合うブロックを探す・管理情報を書く」を省く代わりに、
// 使い方を制限する（プール: 大きさが 1 種類、アリーナ: 個別に解放できない）。
#ifndef ALLOC_H
#define ALLOC_H

#include <stddef.h>

// ---- プール: 同じ大きさのオブジェクトを O(1) で確保・解放する（free list） ----
// 所有権: プールはチャンク（malloc した大きな領域）を所有し、pool_destroy で解放する。
// pool_alloc が返したポインタは、pool_free か pool_destroy まで有効。
// AddressSanitizer 付きでビルドすると、空き枠に毒（poison）を付け、解放後の読み書きを検出する。
struct pool {
  size_t slot_size;        // 1 枠の大きさ（obj_size を切り上げたもの）
  size_t slots_per_chunk;
  void *free_list;         // 空き枠の連結リスト（枠の先頭に次の空き枠へのポインタを書く）
  void *chunks;            // 確保したチャンクの連結リスト
  size_t live;             // 確保中の枠の数（統計とテスト用）
};

// 戻り値: 0 = 成功、-1 = obj_size == 0、slots_per_chunk == 0、または大きさの計算があふれる。
int pool_init(struct pool *p, size_t obj_size, size_t slots_per_chunk);
void *pool_alloc(struct pool *p);         // 失敗（メモリ不足）なら NULL。返すアドレスは 16 バイト境界
void pool_free(struct pool *p, void *x);  // 事前条件: x はこのプールの pool_alloc が返し、まだ解放していない
void pool_destroy(struct pool *p);        // すべてのチャンクを解放する。確保中の枠も無効になる

// ---- アリーナ: 先頭から順に切り出し、まとめて捨てる（bump allocator） ----
// 所有権: アリーナはブロックを所有する。arena_alloc の戻り値は arena_reset / arena_destroy まで有効。
struct arena {
  void *blocks;      // 確保したブロックの連結リスト（先頭が現在のブロック）
  char *cur, *end;   // 現在のブロックの未使用部分 [cur, end)
  size_t block_size; // 新しいブロックの既定の大きさ
};

void arena_init(struct arena *a, size_t block_size);
// align は 2 のべき乗。失敗（あふれ・メモリ不足・align が不正）なら NULL。
void *arena_alloc(struct arena *a, size_t size, size_t align);
void arena_reset(struct arena *a);    // すべての確保を一度に捨てる（ブロックも解放する）
void arena_destroy(struct arena *a);  // arena_reset と同じ

#endif
