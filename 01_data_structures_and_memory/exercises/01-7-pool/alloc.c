// 契約は alloc.h。
#include "alloc.h"

#include <stdint.h>
#include <stdlib.h>

// AddressSanitizer 付きのビルドでだけ、手動の毒（poison）を使う。
// 毒を付けた範囲を読み書きすると ASan が use-after-poison として報告する。
// gcc は __SANITIZE_ADDRESS__ を、clang は __has_feature(address_sanitizer) を定義する。
#if defined(__SANITIZE_ADDRESS__)
#define USE_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define USE_ASAN 1
#endif
#endif
#ifdef USE_ASAN
#include <sanitizer/asan_interface.h>
#define POISON(p, n) ASAN_POISON_MEMORY_REGION((p), (n))
#define UNPOISON(p, n) ASAN_UNPOISON_MEMORY_REGION((p), (n))
#else
#define POISON(p, n) ((void)(p), (void)(n))
#define UNPOISON(p, n) ((void)(p), (void)(n))
#endif

// malloc が返すアドレスは alignof(max_align_t) の倍数（このプラットフォームでは 16）。
// チャンクの先頭に置く管理情報を 16 バイトにして、その後の枠も 16 バイト境界にそろえる。
enum { ALIGN = 16, HEADER = 16 };

static size_t round_up(size_t n, size_t a) { return (n + a - 1) & ~(a - 1); }

// ---- プール ----

int pool_init(struct pool *p, size_t obj_size, size_t slots_per_chunk) {
  if (obj_size == 0 || slots_per_chunk == 0) return -1;
  if (obj_size > SIZE_MAX - (ALIGN - 1)) return -1;  // 切り上げのあふれ
  size_t slot = round_up(obj_size < sizeof(void *) ? sizeof(void *) : obj_size, ALIGN);
  if (slot > (SIZE_MAX - HEADER) / slots_per_chunk) return -1;  // チャンクの大きさのあふれ
  *p = (struct pool){.slot_size = slot, .slots_per_chunk = slots_per_chunk};
  return 0;
}

// 新しいチャンクを確保し、すべての枠を free list に入れる。枠には毒を付ける。
static int pool_grow(struct pool *p) {
  char *chunk = malloc(HEADER + p->slot_size * p->slots_per_chunk);
  if (chunk == NULL) return -1;
  *(void **)chunk = p->chunks;  // チャンクの連結リスト（解放用）
  p->chunks = chunk;
  // 後ろの枠から入れて、先頭の枠が最初に取り出されるようにする（アドレスの昇順に使う）。
  for (size_t i = p->slots_per_chunk; i-- > 0;) {
    char *slot = chunk + HEADER + i * p->slot_size;
    *(void **)slot = p->free_list;
    p->free_list = slot;
    POISON(slot, p->slot_size);
  }
  return 0;
}

void *pool_alloc(struct pool *p) {
  if (p->free_list == NULL && pool_grow(p) != 0) return NULL;
  void *slot = p->free_list;
  UNPOISON(slot, p->slot_size);  // 次の空き枠へのポインタを読む前に毒を外す
  p->free_list = *(void **)slot;
  p->live++;
  return slot;
}

void pool_free(struct pool *p, void *x) {
  *(void **)x = p->free_list;  // 先頭 8 バイトを、次の空き枠へのポインタとして再利用する
  p->free_list = x;
  p->live--;
  POISON(x, p->slot_size);  // 以後の読み書きは ASan が検出する
}

void pool_destroy(struct pool *p) {
  void *c = p->chunks;
  while (c != NULL) {
    void *next = *(void **)c;
    UNPOISON(c, HEADER + p->slot_size * p->slots_per_chunk);  // 毒を外してから free に返す
    free(c);
    c = next;
  }
  *p = (struct pool){0};
}

// ---- アリーナ ----

void arena_init(struct arena *a, size_t block_size) {
  *a = (struct arena){.block_size = block_size < 256 ? 256 : block_size};
}

void *arena_alloc(struct arena *a, size_t size, size_t align) {
  if (align == 0 || (align & (align - 1)) != 0) return NULL;  // 2 のべき乗でない
  if (size > SIZE_MAX - align - HEADER) return NULL;          // 新しいブロックの大きさの計算があふれる
  uintptr_t cur = (uintptr_t)a->cur;
  uintptr_t aligned = (cur + align - 1) & ~(uintptr_t)(align - 1);
  if (a->cur == NULL || aligned + size > (uintptr_t)a->end || aligned < cur) {
    // 足りなければ新しいブロック。要求がブロックより大きければ、その要求専用の大きさにする。
    size_t need = HEADER + size + align;
    size_t bytes = need > a->block_size ? need : a->block_size;
    char *b = malloc(bytes);
    if (b == NULL) return NULL;
    *(void **)b = a->blocks;
    a->blocks = b;
    a->cur = b + HEADER;
    a->end = b + bytes;
    cur = (uintptr_t)a->cur;
    aligned = (cur + align - 1) & ~(uintptr_t)(align - 1);
  }
  a->cur = (char *)(aligned + size);
  return (void *)aligned;
}

void arena_reset(struct arena *a) {
  void *b = a->blocks;
  while (b != NULL) {
    void *next = *(void **)b;
    free(b);
    b = next;
  }
  a->blocks = NULL;
  a->cur = a->end = NULL;
}

void arena_destroy(struct arena *a) { arena_reset(a); }
