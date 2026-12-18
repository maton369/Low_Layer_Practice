// 読む順番 5/5（全体の順番と依存は docs/malloc_basics.md の「読む順番」）
//   前に読む: src/malloc.c
//   次に読む: なし（p06 はここで終わり。次の課題は p07-pipex）
//   このファイルが使う: src/block.c（block_first・block_next・block_in_use）、src/zone.c（g_zones）
//   このファイルを使う: なし（公開する関数）
//
// show_alloc_mem: 確保中のブロックを、番地の昇順に書く（形式は SUBJECT.md）。
// printf は内部で malloc を呼びうるので使わず、数を自分で文字にして write する。
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>

#include "alloc_int.h"
#include "ft_malloc.h"

static void put_str(const char *s) {
  // 00 まで数えて 1 回で書く。
  size_t len = 0;
  while (s[len] != '\0') len++;
  if (write(1, s, len) < 0) return;
}

static void put_number(uintmax_t value, unsigned base, const char *prefix) {
  // value を base 進で書く（前に prefix）。0x7f0000000020 のように、先頭の 0 は書かない。
  //   value = 42、base 10 → "42"
  char digits[32];
  size_t pos = sizeof digits;
  do {
    digits[--pos] = "0123456789abcdef"[value % base];
    value /= base;
  } while (value != 0);
  put_str(prefix);
  if (write(1, digits + pos, sizeof digits - pos) < 0) return;
}

static t_zone *next_zone_after(uintptr_t after) {
  // 番地が after より大きいゾーンのうち、一番小さいもの（全区分から）。これを繰り返すと、番地の昇順に並ぶ。
  // ゾーンの数は少ないので、毎回全部を見る（O(ゾーンの数²)）。
  t_zone *best = NULL;
  for (int kind = 0; kind < KIND_COUNT; kind++)
    for (t_zone *z = g_zones[kind]; z != NULL; z = z->next)
      if ((uintptr_t)z > after && (best == NULL || (uintptr_t)z < (uintptr_t)best)) best = z;
  return best;
}

PUBLIC void show_alloc_mem(void) {
  // 例: malloc(42) と malloc(4242) をした後
  //   TINY : 0x…000
  //   0x…030 - 0x…05a : 42 bytes
  //   SMALL : 0x…000
  //   …
  //   Total : 4284 bytes
  static const char *const NAMES[] = {"TINY : ", "SMALL : ", "LARGE : "};

  // 表示の間も malloc と同じ mutex を持つ。持たないと、辿っている途中でほかのスレッドがブロックを分けたり、
  // ゾーンを munmap したりして、消えた領域を読むことになる。
  // write は malloc を呼ばないので、mutex を持ったまま呼んでも止まらない。
  pthread_mutex_lock(&g_lock);
  uintmax_t total = 0;
  for (t_zone *z = next_zone_after(0); z != NULL; z = next_zone_after((uintptr_t)z)) {
    // ゾーンの区分と番地。
    put_str(NAMES[z->kind]);
    put_number((uintptr_t)z, 16, "0x");
    put_str("\n");

    // 使用中のブロックの、中身の先頭 − 終わり : 頼まれた大きさ。終わり = 先頭 + used。
    for (t_block *b = block_first(z); b != NULL; b = block_next(z, b)) {
      if (!block_in_use(b)) continue;
      uintptr_t start = (uintptr_t)b + HDR_SIZE;
      put_number(start, 16, "0x");
      put_number(start + b->used, 16, " - 0x");
      put_number(b->used, 10, " : ");
      put_str(" bytes\n");
      total += b->used;
    }
  }
  put_number(total, 10, "Total : ");
  put_str(" bytes\n");
  pthread_mutex_unlock(&g_lock);
}
