// 01-1 Step 3: 容量が増えた後に、増える前に取ったポインタを使う（iterator invalidation）。
// exercises/01-1-vec の vec を使う。ASan 付きでビルドすると、解放済みの領域の読み込みとして検出される。
#include <stdio.h>

#include "../../../exercises/01-1-vec/vec.h"

int main(void) {
  struct vec v = VEC_INIT;
  vec_push(&v, 42);
  int64_t *first = &v.data[0];  // cap = 4 の領域を指す
  for (int i = 0; i < 4; i++) vec_push(&v, i);  // 5 個目で cap = 8 の領域に移る
  printf("first=%lld\n", (long long)*first);  // 古い領域を読む
  vec_free(&v);
  return 0;
}
