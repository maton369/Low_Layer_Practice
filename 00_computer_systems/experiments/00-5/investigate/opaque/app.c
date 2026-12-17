#include <stdio.h>
#include "shape.h"

int main(void) {
  struct shape *s = shape_new(3, 4);
  if (!s) return 1;
  printf("w=%d h=%d area=%d\n", shape_width(s), shape_height(s), shape_area(s));
  shape_free(s);
  return 0;
}
