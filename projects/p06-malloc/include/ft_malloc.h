// p06-malloc: 汎用のメモリアロケータ。仕様は SUBJECT.md。このヘッダは変更しない。
// 共有ライブラリ libft_malloc.so として作り、LD_PRELOAD で glibc の malloc を差し替える。
#ifndef FT_MALLOC_H
#define FT_MALLOC_H

#include <stddef.h>

// 標準と同じ名前・同じ契約（C17 7.22.3）。どのスレッドから同時に呼ばれてもよい。
// 返すアドレスは 16 バイト境界（このプラットフォームの alignof(max_align_t)）。
void *malloc(size_t size);
void free(void *ptr);
void *realloc(void *ptr, size_t size);
void *calloc(size_t nmemb, size_t size);  // nmemb * size があふれるなら NULL

// 確保中のブロックを、アドレスの昇順に標準出力へ書く（デバッグ用。形式は SUBJECT.md）。
void show_alloc_mem(void);

#endif
