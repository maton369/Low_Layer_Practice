// 読む順番 1/5（全体の順番と依存は docs/malloc_basics.md の「読む順番」）
//   前に読む: docs/malloc_basics.md
//   次に読む: src/zone.c
//   このファイルが使う: なし
//   このファイルを使う: src/ の全ファイル
//
// p06-malloc の内部の型と関数。公開するのは include/ft_malloc.h の 5 つだけ。設計の判断は DESIGN.md。
//
// ライブラリは -fvisibility=hidden でビルドする（Makefile）。ここに宣言した内部の関数と変数は、ライブラリの外から見えず、
// ライブラリの中からの呼び出しは PLT（p45 の 5.4 節）を通らずに直接の呼び出しになる。外に見せる 5 つの関数だけに
// PUBLIC（visibility("default")）を付ける（malloc.c・show.c）。PLT を通していた最初の版では、
// 時間の約 25% が @plt の中継だった（docs/malloc_basics.md の 5 節）。
#define PUBLIC __attribute__((visibility("default")))
#ifndef ALLOC_INT_H
#define ALLOC_INT_H

#include <pthread.h>
#include <stddef.h>

// ---- 大きさの区分 ----
// 要求の大きさで 3 つに分ける。TINY と SMALL は、まとめて確保したゾーンから切り出す。LARGE は 1 つずつ mmap する。
#define TINY_MAX 128
#define SMALL_MAX 1024
enum { TINY, SMALL, LARGE, KIND_COUNT };

// ---- ブロック: 確保 1 つ分の箱。ヘッダ 16 バイトの直後が、利用者に渡す番地 ----
//
//   例: malloc(42) → 中身の箱は 16 の倍数に切り上げて 48 バイト
//
//   番地     b            b + 16                              b + 16 + 48
//            +-------------+-------------------------------------+
//            | size_flags  |  利用者の 42 バイト + 余り 6 バイト    |
//            | used        |                                     |
//            +-------------+-------------------------------------+
//            <- ヘッダ 16 -> ^ malloc が返す番地（16 の倍数）
//
//   size_flags: 中身の箱の大きさ（16 の倍数なので下位 4 ビットはいつも 0）。その一番下のビットを
//               「使用中なら 1」の印に使う。48 で使用中なら 48 | 1 = 49
//   used:       利用者が頼んだバイト数（42）。show_alloc_mem と realloc の写す量に使う
//
// 次のブロックのヘッダは b + 16 + 48 にある（ブロックはゾーンの中で隙間なく並ぶ）。
typedef struct s_block {
  size_t size_flags;
  size_t used;
} t_block;

#define HDR_SIZE sizeof(t_block)
#define IN_USE ((size_t)1)

// ---- ゾーン: mmap でまとめて受け取った領域。先頭にゾーンのヘッダ、その後にブロックが並ぶ ----
//
//   +--------------+---------+-------+---------+-------+-----+
//   | ゾーンのヘッダ | block 0 | 中身  | block 1 | 中身  | …   |
//   +--------------+---------+-------+---------+-------+-----+
//   <---- 32 ----->                                       ^ ゾーンの終わり（zone + size）
//
//   next:        同じ区分の次のゾーン（区分ごとの連結リスト）
//   size:        mmap した大きさ（ページの倍数）
//   kind:        TINY・SMALL・LARGE
//   used_blocks: 使用中のブロックの数。0 になったら、ゾーンを OS に返せる（全体を辿らずに分かる）
typedef struct s_zone {
  struct s_zone *next;
  size_t size;
  int kind;
  int used_blocks;
  size_t pad;  // 詰め物。next 8 + size 8 + kind 4 + used_blocks 4 + pad 8 = 32 バイト（16 の倍数）にするため
               // （大きさが 16 の倍数かは、下の _Static_assert がコンパイルのときに確かめる）
} t_zone;

#define ZONE_HDR_SIZE sizeof(t_zone)

_Static_assert(sizeof(t_block) % 16 == 0, "ブロックのヘッダは 16 の倍数（返す番地を 16 の倍数にするため）");
_Static_assert(sizeof(t_zone) % 16 == 0, "ゾーンのヘッダは 16 の倍数");

// 区分ごとのゾーンのリスト（zone.c にある本体）。触るのは mutex を持っている間だけ（malloc.c）。
extern t_zone *g_zones[KIND_COUNT];

// 全体を守る 1 つの mutex（malloc.c にある本体）。malloc・free・realloc・show_alloc_mem が持つ。
extern pthread_mutex_t g_lock;

// zone.c
size_t align16(size_t n);
int kind_of(size_t need);
t_zone *zone_create(int kind, size_t need);
void zone_release(t_zone *zone);
t_block *zone_find_block(void *ptr, t_zone **zone_out);

// block.c
size_t block_size(const t_block *b);
int block_in_use(const t_block *b);
t_block *block_first(t_zone *zone);
t_block *block_next(t_zone *zone, t_block *b);
t_block *zone_find_fit(t_zone *zone, size_t need);
void block_split(t_zone *zone, t_block *b, size_t need);
void block_merge_next(t_zone *zone, t_block *b);

#endif
