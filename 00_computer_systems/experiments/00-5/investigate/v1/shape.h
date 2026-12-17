// libshape 1.0 の公開ヘッダ。利用者は struct shape を自分で確保し、フィールドを直接読む。
#ifndef SHAPE_H
#define SHAPE_H
struct shape {
  int w;
  int h;
};
void shape_init(struct shape *s, int w, int h);
int shape_area(const struct shape *s);
#endif
