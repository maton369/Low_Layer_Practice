// 読む順番 2/2
//   前に読む: include/vec.hpp
//   次に読む: なし（tests/test_containers.cpp で動きを確かめる）
//   このファイルが使う: <utility>（std::exchange・std::forward）
//   このファイルを使う: tests/test_containers.cpp
//
// Unique<T>: ヒープの上のオブジェクト 1 つの「持ち主」を表すポインタ（std::unique_ptr の小さな版）。
// C で「この malloc の結果は、誰が free するのか」をコメントで約束していたことを、型で表す。
//
//   Unique<T> a（スタックの上）          ヒープ
//   ptr_ ────────────────────────────>  T のオブジェクト
//
//   - 持ち主は、いつも多くても 1 人。コピーはできない（2 人が持つと、2 人とも delete して二重解放になる）
//   - ムーブで持ち主を移せる。移された側は nullptr になる（もう delete しない）
//   - 持ち主のデストラクタが delete する。例外で関数を抜けるときも、スタックの上のオブジェクトのデストラクタは呼ばれるので
//     （スタックの巻き戻し）、途中で return・throw しても漏れない
//
// 大きさはポインタ 1 つと同じ（tests で sizeof を比べる）。実行時の費用は、生のポインタと変わらない（docs 4 節の観測）。
#ifndef LOWLAYER_UNIQUE_HPP
#define LOWLAYER_UNIQUE_HPP

#include <utility>

template <typename T>
class Unique {
 public:
  Unique() noexcept = default;
  // explicit: 生のポインタから黙って Unique が作られないようにする（関数に生のポインタを渡しただけで、
  // その関数の引数の Unique が持ち主になり、関数の終わりで delete してしまう事故を防ぐ）
  explicit Unique(T* p) noexcept : ptr_(p) {}

  ~Unique() { delete ptr_; }  // nullptr の delete は何もしない【仕様】

  // コピーを禁止する（= delete）。書かなければ、コンパイラがポインタを写すだけのコピーを作ってしまう（二重解放）
  Unique(const Unique&) = delete;
  Unique& operator=(const Unique&) = delete;

  // ムーブ: 持ち主を移す
  //   例: Unique<int> a(new int(7)); Unique<int> b(std::move(a));
  //   前  a.ptr_ → [7]   b.ptr_ = （まだない）
  //   後  a.ptr_ = nullptr   b.ptr_ → [7]
  Unique(Unique&& other) noexcept : ptr_(std::exchange(other.ptr_, nullptr)) {}

  Unique& operator=(Unique&& other) noexcept {
    // 自分が持っていたものを delete してから、other のものを受け取る。自分自身へのムーブ（a = std::move(a)）では、
    // reset が先に自分のポインタを nullptr にしてから delete するので、何も起きない（release で取り出した値を渡す）
    reset(other.release());
    return *this;
  }

  T* get() const noexcept { return ptr_; }
  T& operator*() const noexcept { return *ptr_; }
  T* operator->() const noexcept { return ptr_; }
  explicit operator bool() const noexcept { return ptr_ != nullptr; }

  T* release() noexcept {
    // 持ち主をやめる（delete しない）。返したポインタの持ち主は、呼び出し元になる
    return std::exchange(ptr_, nullptr);
  }

  void reset(T* p = nullptr) noexcept {
    // 新しいものを持ち、古いものを delete する。古いものを先に取り外してから delete する
    // （delete の途中で、そのオブジェクトのデストラクタがこの Unique を触っても、壊れた ptr_ を見ないように）
    //   例: ptr_ → [7]、reset(new int(8)) → ptr_ → [8]、[7] を delete
    T* old = std::exchange(ptr_, p);
    delete old;
  }

 private:
  T* ptr_ = nullptr;
};

// make_unique と同じ: new と Unique の生成を 1 つの式にまとめる（new だけして、Unique に渡す前に例外が出ると漏れるため）
template <typename T, typename... Args>
Unique<T> make_unique_ptr(Args&&... args) {
  return Unique<T>(new T(std::forward<Args>(args)...));
}

#endif
