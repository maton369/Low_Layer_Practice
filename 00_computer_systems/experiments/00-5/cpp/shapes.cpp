// 00-5 Step 3: C++ の name mangling と、仮想関数呼び出し（vtable）の機械語を観測する。
#include <cstdio>
#include <memory>
#include <vector>

namespace geo {

struct Shape {
  virtual ~Shape() = default;
  virtual double area() const = 0;
  virtual const char *name() const { return "shape"; }
};

struct Rect : Shape {
  double w, h;
  Rect(double w_, double h_) : w(w_), h(h_) {}
  double area() const override { return w * h; }
  const char *name() const override { return "rect"; }
};

struct Circle : Shape {
  double r;
  explicit Circle(double r_) : r(r_) {}
  double area() const override { return 3.0 * r * r; }
};

// オーバーロード: 名前は同じでも引数の型が違うので、mangling 後のシンボル名は別になる。
double scale(double x, int k) { return x * k; }
double scale(double x, double k) { return x * k; }

}  // namespace geo

// 仮想呼び出し: s の型はコンパイル時に分からないので、vtable を経由して呼ぶ。
__attribute__((noinline)) double total_area(const std::vector<std::unique_ptr<geo::Shape>> &v) {
  double t = 0;
  for (const auto &s : v) t += s->area();
  return t;
}

int main() {
  std::vector<std::unique_ptr<geo::Shape>> v;
  v.push_back(std::make_unique<geo::Rect>(2, 3));
  v.push_back(std::make_unique<geo::Circle>(1));
  std::printf("total=%g first=%s second=%s scale=%g %g\n", total_area(v), v[0]->name(),
              v[1]->name(), geo::scale(1.5, 2), geo::scale(1.5, 2.0));
  std::printf("sizeof(Rect)=%zu sizeof(Circle)=%zu\n", sizeof(geo::Rect), sizeof(geo::Circle));
}
