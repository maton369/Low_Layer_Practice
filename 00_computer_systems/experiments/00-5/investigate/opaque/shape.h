// 修正版の公開ヘッダ: struct shape の中身を公開しない（不透明型、opaque pointer）。
// 利用者は大きさもフィールドの位置も知らないので、ライブラリ側でフィールドを足しても利用者を再ビルドしなくてよい。
#ifndef SHAPE_H
#define SHAPE_H
struct shape;
struct shape *shape_new(int w, int h);  // 失敗したら NULL
void shape_free(struct shape *s);
int shape_width(const struct shape *s);
int shape_height(const struct shape *s);
int shape_area(const struct shape *s);
#endif
