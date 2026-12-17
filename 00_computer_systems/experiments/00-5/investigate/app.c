// libshape を使うアプリ。ビルドしたときのヘッダ（1.0）で struct shape の配置を決める。
#include <stdio.h>
#include "shape.h"

int main(void) {
  struct shape s;
  shape_init(&s, 3, 4);
  printf("w=%d h=%d area=%d\n", s.w, s.h, shape_area(&s));
  return 0;
}
