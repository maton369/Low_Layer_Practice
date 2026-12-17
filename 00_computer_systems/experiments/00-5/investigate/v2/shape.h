// libshape 1.1 の公開ヘッダ。種類（kind）を先頭に追加した。関数の名前と引数は 1.0 と同じ。
#ifndef SHAPE_H
#define SHAPE_H
struct shape {
  int kind;
  int w;
  int h;
};
void shape_init(struct shape *s, int w, int h);
int shape_area(const struct shape *s);
#endif
