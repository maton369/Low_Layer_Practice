// p06-malloc の実装。契約は include/ft_malloc.h、仕様は SUBJECT.md。
// スターター: すべて失敗を返す。ここを実装する（ファイルを分けてよい）。
// 注意: このライブラリの中では標準の malloc や printf（内部で malloc を呼びうる）を使えない。
#include "ft_malloc.h"

void *malloc(size_t size) {
  (void)size;
  return NULL;
}

void free(void *ptr) { (void)ptr; }

void *realloc(void *ptr, size_t size) {
  (void)ptr;
  (void)size;
  return NULL;
}

void *calloc(size_t nmemb, size_t size) {
  (void)nmemb;
  (void)size;
  return NULL;
}

void show_alloc_mem(void) {}
