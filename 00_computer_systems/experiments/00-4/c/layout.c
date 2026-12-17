// 00-4 Step 3: 構造体のフィールドの並び順で、大きさとパディングがどう変わるかを観測する。
#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// 宣言順: 1 バイト → 8 バイト → 1 バイト。
struct mixed {
  char a;
  int64_t x;
  char b;
};

// 大きいフィールドを先に並べた版。
struct sorted {
  int64_t x;
  char a;
  char b;
};

// 配列の要素として並べたとき、要素の大きさは alignof の倍数になる（次の要素の x も 8 バイト境界に置くため）。
struct tail {
  int64_t x;
  char a;
};

#define SHOW(T)                                                                     \
  printf("%-14s size=%2zu align=%zu", #T, sizeof(T), alignof(T));
#define OFF(T, f) printf("  %s@%zu", #f, offsetof(T, f))

int main(void) {
  SHOW(struct mixed) OFF(struct mixed, a); OFF(struct mixed, x); OFF(struct mixed, b); puts("");
  SHOW(struct sorted) OFF(struct sorted, x); OFF(struct sorted, a); OFF(struct sorted, b); puts("");
  SHOW(struct tail) OFF(struct tail, x); OFF(struct tail, a); puts("");
  struct mixed m[1000];
  struct sorted s[1000];
  printf("1000 要素の配列: mixed=%zu バイト、sorted=%zu バイト\n", sizeof m, sizeof s);
  return 0;
}
