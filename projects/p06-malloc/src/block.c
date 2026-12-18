// 読む順番 3/5（全体の順番と依存は docs/malloc_basics.md の「読む順番」）
//   前に読む: src/zone.c
//   次に読む: src/malloc.c
//   このファイルが使う: なし
//   このファイルを使う: src/zone.c、src/malloc.c、src/show.c
//
// ゾーンの中のブロックを辿る・探す・分ける・まとめる。ブロックの図は alloc_int.h。
//
//   例（行ごとのコメントで使う）: TINY のゾーン（20480 バイト）で malloc(42) をしたところ
//
//   ゾーン  +32           +32+16+48=+96        +96+16+20368=+20480（終わり）
//   | hdr | blk A 48 使用中 | blk B 20368 空き  |
#include <stdint.h>

#include "alloc_int.h"

size_t block_size(const t_block *b) {
  // 中身の大きさ。印のビット（一番下）を消す。49 → 48
  return b->size_flags & ~IN_USE;
}

int block_in_use(const t_block *b) {
  // 使用中なら 1。49 → 1、20368 → 0
  return (int)(b->size_flags & IN_USE);
}

t_block *block_first(t_zone *zone) {
  // ゾーンの最初のブロック。ゾーンのヘッダ（32 バイト）の直後。
  return (t_block *)((char *)zone + ZONE_HDR_SIZE);
}

t_block *block_next(t_zone *zone, t_block *b) {
  // 次のブロック。ヘッダ 16 + 中身の大きさだけ先。ゾーンの終わりに着いたら NULL。
  //   A（+32、48）→ +32 + 16 + 48 = +96 の B
  //   B（+96、20368）→ +96 + 16 + 20368 = +20480 = 終わり → NULL
  char *next = (char *)b + HDR_SIZE + block_size(b);
  return next < (char *)zone + zone->size ? (t_block *)next : NULL;
}

void block_merge_next(t_zone *zone, t_block *b) {
  // b のすぐ後ろに続く空きブロックを、b に吸収する（何個続いていても全部）。b 自身は空きでも使用中でもよい。
  // 前の空きとはここではまとめない（前のブロックを知る手段がない）。前とは、malloc が探す途中（zone_find_fit）でまとまる。
  //
  //   まとめる前   | b 48 | 32 空き | 16 空き | 64 使用中 |
  //   まとめた後   | b 48 + 16 + 32 + 16 + 16 = 128 | 64 使用中 |   ← 間にあったヘッダ 16 バイトも中身になる
  t_block *next = block_next(zone, b);
  while (next != NULL && !block_in_use(next)) {
    b->size_flags = (block_size(b) + HDR_SIZE + block_size(next)) | (b->size_flags & IN_USE);
    next = block_next(zone, b);
  }
}

t_block *zone_find_fit(t_zone *zone, size_t need) {
  // need バイト以上の空きブロックを、先頭から探して最初に見つかったものを返す（first-fit）。なければ NULL。
  // 空きブロックに着いたら、後ろに続く空きをまとめてから大きさを比べる（free のときに前の空きとまとめなかった分を、ここでまとめる）。
  // まとめないと、大きな空きがあるのに小さな空きに分かれたままで、大きな要求に使えない（外部断片化。SUBJECT.md の問い 3）。
  //   need 48: A は使用中 → B は空きで 20368 >= 48 → B
  for (t_block *b = block_first(zone); b != NULL; b = block_next(zone, b)) {
    if (block_in_use(b)) continue;
    block_merge_next(zone, b);
    if (block_size(b) >= need) return b;
  }
  return NULL;
}

void block_split(t_zone *zone, t_block *b, size_t need) {
  // 空きブロック b の前の need バイトを使い、残りが「ヘッダ + 最小の中身 16」以上あれば、新しい空きブロックに分ける。
  // 残りが小さすぎれば分けない（その分は b の中身の余りになる）。
  //
  //   分ける前   | blk 20432 空き                              |
  //   分けた後   | blk 48 | blk 20432 − 48 − 16 = 20368 空き     |
  (void)zone;
  size_t size = block_size(b);
  if (size < need + HDR_SIZE + 16) return;

  // 後ろの空きブロックのヘッダを、b の中身の need バイト目の後ろに書く。
  t_block *rest = (t_block *)((char *)b + HDR_SIZE + need);
  rest->size_flags = size - need - HDR_SIZE;
  rest->used = 0;

  // b を need バイトに縮める（印はそのまま保つ）。
  b->size_flags = need | (b->size_flags & IN_USE);
}
