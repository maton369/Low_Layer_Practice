// make validate 専用: malloc を差し替えない（glibc の malloc のまま）共有ライブラリ。
// テストの「汎用の検査」が、正しいアロケータ（glibc）で通ることを確かめるために使う。
#include <stdio.h>
void show_alloc_mem(void) { puts("Total : 0 bytes"); }
