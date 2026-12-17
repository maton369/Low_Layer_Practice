#include "shape.h"
void shape_init(struct shape *s, int w, int h) {
  s->w = w;
  s->h = h;
}
int shape_area(const struct shape *s) { return s->w * s->h; }
