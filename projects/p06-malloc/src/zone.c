// 読む順番 2/5（全体の順番と依存は docs/malloc_basics.md の「読む順番」）
//   前に読む: src/alloc_int.h
//   次に読む: src/block.c
//   このファイルが使う: src/block.c（block_first・block_next・block_size）
//   このファイルを使う: src/malloc.c（zone_create・zone_release・zone_find_block・kind_of・align16）、src/show.c（g_zones）
//
// ゾーンを OS から受け取る（mmap）・返す（munmap）・探す。
#define _DEFAULT_SOURCE  // MAP_ANONYMOUS を使うため（-std=c17 では既定で見えない）
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>

#include "alloc_int.h"

// 区分ごとのゾーンのリスト。最初はどれも空。
t_zone *g_zones[KIND_COUNT];

size_t align16(size_t n) {
  // 16 の倍数に切り上げる。下位 4 ビットを足して切り捨てる。
  //   42 → (42 + 15) & ~15 = 57 & ~15 = 48
  return (n + 15) & ~(size_t)15;
}

int kind_of(size_t need) {
  // 中身の大きさ（16 の倍数）で区分を決める。48 → TINY、1024 → SMALL、4096 → LARGE
  if (need <= TINY_MAX) return TINY;
  if (need <= SMALL_MAX) return SMALL;
  return LARGE;
}

static size_t page_round(size_t n) {
  // ページの大きさ（この環境では 4096）の倍数に切り上げる。mmap はページ単位でしか渡さないため。
  //   18464 → 20480（5 ページ）
  size_t page = (size_t)getpagesize();
  return (n + page - 1) / page * page;
}

static size_t zone_bytes(int kind, size_t need) {
  // ゾーンを何バイト mmap するか。TINY・SMALL は、その区分の最大の大きさのブロックが 128 個入る大きさ
  // （仕様は 100 個以上）。LARGE は、その確保 1 つ分。
  //   TINY:  32 + 128 × (128 + 16) = 18464  → 20480（5 ページ、最大の大きさなら 142 個入る）
  //   SMALL: 32 + 128 × (1024 + 16) = 133152 → 135168（33 ページ）
  //   LARGE: 32 + 16 + need
  if (kind == TINY) return page_round(ZONE_HDR_SIZE + 128 * (TINY_MAX + HDR_SIZE));
  if (kind == SMALL) return page_round(ZONE_HDR_SIZE + 128 * (SMALL_MAX + HDR_SIZE));
  return page_round(ZONE_HDR_SIZE + HDR_SIZE + need);
}

t_zone *zone_create(int kind, size_t need) {
  // 新しいゾーンを mmap し、全体を 1 つの空きブロックにして、区分のリストの先頭に入れる。失敗したら NULL。
  //
  // 以下の行ごとの例: kind = TINY（最初の malloc(42) で、TINY のゾーンがまだないとき）

  // 大きさ。20480 バイト
  size_t bytes = zone_bytes(kind, need);

  // OS に、読み書きできる、どのファイルとも結び付かない（MAP_ANONYMOUS）領域を頼む。ここで処理がカーネルに移る。
  // 返る番地はページの境目（4096 の倍数）で、中身は 0 で埋まっている【環境（Linux の mmap）】。
  void *mem = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (mem == MAP_FAILED) return NULL;

  // ゾーンのヘッダを書く。
  //   zone（例: 番地 …000）  | next = 前の先頭 | size 20480 | kind TINY |
  t_zone *zone = mem;
  zone->size = bytes;
  zone->kind = kind;
  zone->used_blocks = 0;

  // 残り全部を、1 つの空きブロックにする。中身の大きさ = 20480 − 32 − 16 = 20432（16 の倍数）
  //   block（…020）  | size_flags 20432（空き） | used 0 |
  t_block *first = block_first(zone);
  first->size_flags = bytes - ZONE_HDR_SIZE - HDR_SIZE;
  first->used = 0;

  // 区分のリストの先頭に入れる（p01 の ft_lstadd_front と同じ 2 行）。
  zone->next = g_zones[kind];
  g_zones[kind] = zone;
  return zone;
}

void zone_release(t_zone *zone) {
  // ゾーンをリストから外し、OS に返す（munmap）。返した後、この領域の番地を読むと落ちる。

  // リストの中で zone を指している箱を探す（p03 の state_remove と同じ、箱の番地を持って辿る方法）。
  t_zone **link = &g_zones[zone->kind];
  while (*link != NULL && *link != zone) link = &(*link)->next;
  if (*link == zone) *link = zone->next;

  // 領域全体を返す。大きさは mmap したときの値。
  munmap(zone, zone->size);
}

t_block *zone_find_block(void *ptr, t_zone **zone_out) {
  // ptr が、どこかのゾーンの使用中のブロックの中身の先頭（malloc が返した番地）なら、そのブロックを返す。そうでなければ NULL。
  // 自分が返していない番地（ほかの確保関数の番地）を free されても、何もしないで済むようにする。
  //
  // 確かめるのは 3 つだけで、ブロックは辿らない（最初の版は先頭から辿っていて、時間の約 25% を使っていた。docs の 5 節）:
  //   1. どこかのゾーンの、最初のブロックの中身から終わりまでの範囲に入っている
  //   2. 16 の倍数（ブロックの中身の先頭は、どれも 16 の倍数）
  //   3. 番地の 16 バイト前のヘッダに、使用中の印がある
  // ゾーンの中の、ブロックの先頭でない番地（利用者の誤り）は見分けられない。DESIGN.md に書いた割り切り。
  //
  // 以下の行ごとの例: ptr = 0x…030（TINY のゾーン 0x…000 の最初のブロックの中身）
  uintptr_t p = (uintptr_t)ptr;
  if (p % 16 != 0) return NULL;
  for (int kind = 0; kind < KIND_COUNT; kind++)
    for (t_zone *zone = g_zones[kind]; zone != NULL; zone = zone->next) {
      // 範囲: 0x…000 + 32 + 16 = 0x…030 から 0x…000 + 20480 の手前まで → 入っている
      uintptr_t start = (uintptr_t)zone + ZONE_HDR_SIZE + HDR_SIZE, end = (uintptr_t)zone + zone->size;
      if (p < start || p >= end) continue;

      // ヘッダは 16 バイト前。使用中でなければ（二重の free など）NULL。
      t_block *b = (t_block *)(p - HDR_SIZE);
      if (!block_in_use(b)) return NULL;
      *zone_out = zone;
      return b;
    }
  return NULL;
}
