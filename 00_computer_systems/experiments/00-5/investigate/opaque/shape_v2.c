// 不透明型の実装 v2。構造体の定義はこのファイルの中だけにある。
#include <stdlib.h>
#include "shape.h"
struct shape { int kind; int w; int h; };
struct shape *shape_new(int w, int h) {
  struct shape *s = malloc(sizeof *s);
  if (s) { s->kind = 1; s->w = w; s->h = h; }
  return s;
}
void shape_free(struct shape *s) { free(s); }
int shape_width(const struct shape *s) { return s->w; }
int shape_height(const struct shape *s) { return s->h; }
int shape_area(const struct shape *s) { return s->w * s->h; }
