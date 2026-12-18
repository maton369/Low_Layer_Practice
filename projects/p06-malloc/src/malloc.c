// 読む順番 4/5（全体の順番と依存は docs/malloc_basics.md の「読む順番」）
//   前に読む: src/block.c
//   次に読む: src/show.c
//   このファイルが使う: src/zone.c、src/block.c、p01-libft の ft_memcpy・ft_memset
//   このファイルを使う: なし（公開する関数。LD_PRELOAD で、プログラムと glibc の中の malloc の呼び出しがここに来る）
//
// malloc・free・realloc・calloc。全体を 1 つの mutex で守る（どのスレッドから同時に呼ばれてもよい契約）。
//
// 注意: この中では、標準の malloc の仲間と、内部で malloc を呼ぶ関数（printf など）を使えない。
// 使うと、自分自身を呼び直し、mutex を持ったまま同じ mutex を取りに行って止まる（デッドロック）。
#include <pthread.h>
#include <stdint.h>

#include "alloc_int.h"
#include "ft_malloc.h"
#include "libft.h"

// 1 つの mutex（show.c も使うので static にしない。宣言は alloc_int.h）。PTHREAD_MUTEX_INITIALIZER で、
// プログラムの開始時から使える状態にする（malloc は main より前、glibc の初期化の中でも呼ばれるので、初期化の関数を呼ぶ時間がない）。
pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;  // ライブラリの中だけで見える（-fvisibility=hidden）

static void *malloc_locked(size_t size) {
  // mutex を持っている間に呼ぶ malloc の本体。
  //
  // 以下の行ごとの例: malloc(42)、TINY のゾーンがまだない

  // とても大きい要求は、切り上げやヘッダの足し算であふれるので断る（mmap もどうせ失敗する）。
  if (size > SIZE_MAX / 2) return NULL;

  // 中身の大きさ。0 も 16 にして、ほかと区別できる番地を返す（malloc(0) は NULL か、free できる番地を返す契約）。
  //   42 → 48
  size_t need = align16(size == 0 ? 1 : size);

  // 区分。48 → TINY
  int kind = kind_of(need);

  // LARGE は、毎回その確保だけのゾーンを作る（ゾーン全体が 1 つのブロック）。
  t_block *b = NULL;
  t_zone *zone = NULL;
  if (kind == LARGE) {
    zone = zone_create(LARGE, need);
    if (zone == NULL) return NULL;
    b = block_first(zone);
  } else {
    // TINY・SMALL は、既存のゾーンから最初に入る空きを探す。
    for (zone = g_zones[kind]; zone != NULL; zone = zone->next)
      if ((b = zone_find_fit(zone, need)) != NULL) break;

    // どのゾーンにも入らなければ、新しいゾーンを作り、その最初の（全体の）空きブロックを使う。
    //   最初の malloc(42) はここ。新しい TINY のゾーン（20480 バイト）の、20432 バイトの空きブロック
    if (b == NULL) {
      if ((zone = zone_create(kind, need)) == NULL) return NULL;
      b = block_first(zone);
    }

    // 必要な分だけ使い、残りを空きブロックとして分ける。| 48 | 20368 空き |
    block_split(zone, b, need);
  }

  // 使用中の印を付け、頼まれた大きさを覚え、ゾーンの使用中の数を増やす。size_flags 48 → 49、used 42、used_blocks 0 → 1
  b->size_flags |= IN_USE;
  b->used = size;
  zone->used_blocks++;

  // ヘッダの直後の番地を返す。ヘッダもゾーンのヘッダも 16 の倍数なので、16 の倍数になる。
  return (char *)b + HDR_SIZE;
}

static void free_locked(void *ptr) {
  // mutex を持っている間に呼ぶ free の本体。
  //
  // 以下の行ごとの例: 上の malloc(42) で返した番地を free する

  // 自分が返した番地か調べ、ブロックとゾーンを得る。知らない番地なら何もしない（DESIGN.md）。
  t_zone *zone;
  t_block *b = zone_find_block(ptr, &zone);
  if (b == NULL) return;

  // 空きにする。size_flags 49 → 48、used 0、ゾーンの使用中の数 1 → 0
  b->size_flags &= ~IN_USE;
  b->used = 0;
  zone->used_blocks--;

  // LARGE は、ゾーンごと OS に返す。
  if (zone->kind == LARGE) {
    zone_release(zone);
    return;
  }

  // すぐ後ろの空きとまとめる。| 48 空き | 20368 空き | → | 20432 空き |（前の空きとは、次の malloc の探索でまとまる）
  block_merge_next(zone, b);

  // ゾーンの使用中が 0 になり、同じ区分にほかのゾーンもあれば、このゾーンを OS に返す。
  // 区分の最後の 1 つは残す（確保と解放を繰り返すたびに mmap と munmap をしないため）。
  if (zone->used_blocks == 0 && (g_zones[zone->kind] != zone || zone->next != NULL)) zone_release(zone);
}

PUBLIC void *malloc(size_t size) {
  pthread_mutex_lock(&g_lock);
  void *p = malloc_locked(size);
  pthread_mutex_unlock(&g_lock);
  return p;
}

PUBLIC void free(void *ptr) {
  // free(NULL) は何もしない（契約）。mutex も取らない。
  if (ptr == NULL) return;
  pthread_mutex_lock(&g_lock);
  free_locked(ptr);
  pthread_mutex_unlock(&g_lock);
}

PUBLIC void *realloc(void *ptr, size_t size) {
  // ptr の箱を size バイトにする。その場で足りればそのまま、足りなければ新しい箱に写す。
  //
  // 以下の行ごとの例: ptr は malloc(42) の番地（中身 48）、すぐ後ろが 20368 の空き。realloc(ptr, 100)

  // realloc(NULL, n) は malloc(n)。realloc(p, 0) は glibc と同じく、解放して NULL を返す。
  if (ptr == NULL) return malloc(size);
  if (size == 0) {
    free(ptr);
    return NULL;
  }
  if (size > SIZE_MAX / 2) return NULL;
  size_t need = align16(size);  // 100 → 112

  pthread_mutex_lock(&g_lock);
  t_zone *zone;
  t_block *b = zone_find_block(ptr, &zone);
  if (b == NULL) {
    // 自分の番地ではない。中身の大きさが分からないので写せない。NULL を返す（元の箱はそのまま）。
    pthread_mutex_unlock(&g_lock);
    return NULL;
  }

  // 1. 今の中身で足りる（縮める場合も含む）。TINY・SMALL なら余りを空きとして分ける。
  if (need <= block_size(b)) {
    if (zone->kind != LARGE) block_split(zone, b, need);
    b->used = size;
    pthread_mutex_unlock(&g_lock);
    return ptr;
  }

  // 2. すぐ後ろのブロックが空きで、合わせれば足りるなら、その場で伸ばす（写さない。SUBJECT.md の問い 4）。
  //   48 + 16 + 20368 = 20432 >= 112 → 合わせてから 112 に分ける。| 112 | 20304 空き |
  if (zone->kind != LARGE) {
    t_block *next = block_next(zone, b);
    if (next != NULL && !block_in_use(next) && block_size(b) + HDR_SIZE + block_size(next) >= need &&
        kind_of(need) == zone->kind) {
      b->size_flags = (block_size(b) + HDR_SIZE + block_size(next)) | IN_USE;
      block_split(zone, b, need);
      b->used = size;
      pthread_mutex_unlock(&g_lock);
      return ptr;
    }
  }

  // 3. その場では伸ばせない。新しい箱を確保し、元の中身（頼まれていた大きさまで）を写して、元を解放する。
  //    malloc と free は自分で mutex を取るので、先に放す（同じ mutex を 2 回取ると止まる）。
  size_t old_used = b->used;
  pthread_mutex_unlock(&g_lock);
  void *fresh = malloc(size);
  if (fresh == NULL) return NULL;  // 失敗したら、元の箱はそのまま（契約）
  ft_memcpy(fresh, ptr, old_used < size ? old_used : size);
  free(ptr);
  return fresh;
}

PUBLIC void *calloc(size_t nmemb, size_t size) {
  // nmemb × size バイトを確保して 0 で埋める。掛け算があふれるなら NULL（p01 の ft_calloc と同じ検査）。
  if (size != 0 && nmemb > SIZE_MAX / size) return NULL;
  size_t total = nmemb * size;
  void *p = malloc(total);

  // 再利用したブロックには、前の中身が残っている。mmap したばかりの領域は 0 だが、区別せずに必ず埋める。
  if (p != NULL) ft_memset(p, 0, total);
  return p;
}
