// 読む順番 1/2（全体の順番と前提は docs/cpp_basics.md の「読む順番」）
//   前に読む: docs/cpp_basics.md
//   次に読む: include/unique.hpp
//   このファイルが使う: <new>（operator new・placement new）、<utility>（std::move・std::move_if_noexcept）
//   このファイルを使う: tests/test_containers.cpp
//
// Vec<T>: 動的配列（std::vector の小さな版）。p01 の C で手で書いていた「確保・伸長・解放」を、C++ の
// RAII（Resource Acquisition Is Initialization: 資源の解放を、オブジェクトの寿命の終わり＝デストラクタに結びつける）で表す。
//
//   持つもの（例: Vec<int> に 10・20・30 を入れた後。容量 4）
//
//   Vec のオブジェクト（スタックの上）       ヒープの上の 1 つの塊（::operator new で確保した、生のメモリ）
//   data_     ───────────────────────────>  [0] 10   [1] 20   [2] 30   [3] （まだ作っていない箱）
//   size_     3                                  ↑ ここまでは T のオブジェクトが「生きている」
//   capacity_ 4                                                            ↑ ここは生のメモリ（デストラクタを呼ばない）
//
// C の malloc と違うのは、「メモリの確保」と「オブジェクトの生成」を分けること。容量 4 の塊を確保しても、
// T を 4 つ作るわけではない（T が重い型なら、使わない箱まで作ると無駄で、既定のコンストラクタがない型もある）。
// 作るのは push_back のとき（placement new）、壊すのは pop_back・clear・デストラクタのとき（明示的なデストラクタの呼び出し）。
#ifndef LOWLAYER_VEC_HPP
#define LOWLAYER_VEC_HPP

#include <cstddef>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

template <typename T>
class Vec {
 public:
  Vec() noexcept = default;

  ~Vec() {
    // 生きているオブジェクトを壊してから、メモリを返す（逆にすると、壊す前にメモリが消える）。
    clear();
    ::operator delete(data_);
  }

  // コピー: 新しい塊を確保して、要素を 1 つずつコピーで作る（2 つの Vec は、別々の塊を持つ。深いコピー）。
  //   例: a = [10, 20]（容量 2）→ Vec b(a) → b は別の塊 [10, 20]（容量 2）。b[0] を変えても a は変わらない
  Vec(const Vec& other) : Vec() {
    // 途中のコピーで例外が出たとき: ふつう、コンストラクタが例外で終わるとデストラクタは呼ばれない。しかし、ここでは
    // 委譲コンストラクタ Vec() が先に終わっているので、このオブジェクトは「でき上がった」とみなされ、例外で抜けるときに
    // デストラクタが呼ばれる【仕様（C++ の [except.ctor]）】。そのため、作った分の後始末はデストラクタに任せられる。
    reserve(other.size_);
    for (std::size_t i = 0; i < other.size_; ++i) push_back(other.data_[i]);
  }

  // ムーブ: 塊の持ち主を移す。要素は 1 つも作らない・写さない。移された側は空になる。
  //   例: a = [10, 20] → Vec b(std::move(a)) → b.data_ は a が持っていた塊、a は data_ = nullptr・size 0
  // noexcept: ポインタと数を写すだけなので、例外は出ない。これを約束しておくと、Vec<Vec<T>> が伸びるときに、
  // 中の Vec をコピーでなくムーブで移せる（下の grow。docs 3 節）。
  Vec(Vec&& other) noexcept
      : data_(std::exchange(other.data_, nullptr)),
        size_(std::exchange(other.size_, 0)),
        capacity_(std::exchange(other.capacity_, 0)) {}

  // コピー代入とムーブ代入を 1 つで書く（copy-and-swap）。引数を「値で」受け取るので、呼び出し元が左辺値なら
  // コピーで、右辺値ならムーブで other が作られる。その後、自分と入れ替える。古い中身は other と一緒に消える。
  //   - 自分への代入（a = a）でも正しい（コピーを作ってから入れ替えるので）
  //   - other を作る段階で例外が出ても、*this は変わっていない（強い例外保証）
  Vec& operator=(Vec other) noexcept {
    swap(other);
    return *this;
  }

  void swap(Vec& other) noexcept {
    std::swap(data_, other.data_);
    std::swap(size_, other.size_);
    std::swap(capacity_, other.capacity_);
  }

  std::size_t size() const noexcept { return size_; }
  std::size_t capacity() const noexcept { return capacity_; }
  bool empty() const noexcept { return size_ == 0; }
  T& operator[](std::size_t i) noexcept { return data_[i]; }
  const T& operator[](std::size_t i) const noexcept { return data_[i]; }
  T* begin() noexcept { return data_; }
  T* end() noexcept { return data_ + size_; }
  const T* begin() const noexcept { return data_; }
  const T* end() const noexcept { return data_ + size_; }

  T& at(std::size_t i) {
    // operator[] と違い、範囲を確かめる。範囲外は std::out_of_range（std::vector::at と同じ）
    if (i >= size_) throw std::out_of_range("Vec::at");
    return data_[i];
  }

  void push_back(const T& value) { emplace_back(value); }
  void push_back(T&& value) { emplace_back(std::move(value)); }

  template <typename... Args>
  T& emplace_back(Args&&... args) {
    // 末尾に、args からその場で T を作る（コピーもムーブもしない）。容量が足りなければ 2 倍に伸ばす。
    //
    // 例: [10, 20]（容量 2）に emplace_back(30)
    //   1. 容量が足りない → grow で、容量 4 の新しい塊を確保
    //   2. 新しい塊の [2] に 30 を作る        ← 古い要素を移す「前」に作る（下の注意）
    //   3. 古い [10, 20] を新しい塊の [0]・[1] に移し、古い塊を返す
    //
    // 注意（自分の要素を渡されたとき）: v.push_back(v[0]) では、value は古い塊の [0] を指す。先に古い要素を移して
    // 古い塊を返すと、value は消えた箱を指し、壊れた値を写す（解放後の使用）。新しい要素を先に作れば、value はまだ生きている。
    if (size_ == capacity_) {
      std::size_t new_cap = capacity_ == 0 ? 1 : capacity_ * 2;
      return grow_and_emplace(new_cap, std::forward<Args>(args)...);
    }
    // placement new: すでにあるメモリ（data_ + size_）の上に、オブジェクトを作る（メモリは確保しない）
    T* slot = ::new (static_cast<void*>(data_ + size_)) T(std::forward<Args>(args)...);
    ++size_;
    return *slot;
  }

  void pop_back() noexcept {
    // 末尾のオブジェクトを壊す（メモリはそのまま。容量は減らない）
    --size_;
    data_[size_].~T();
  }

  void clear() noexcept {
    // 後ろから壊す（作った順の逆。std::vector と同じ順にしておく）
    while (size_ > 0) pop_back();
  }

  void reserve(std::size_t new_cap) {
    // 容量を少なくとも new_cap にする（要素は変えない）。
    if (new_cap <= capacity_) return;
    T* fresh = static_cast<T*>(::operator new(new_cap * sizeof(T)));
    try {
      relocate_into(fresh);
    } catch (...) {
      ::operator delete(fresh);  // relocate_into は作った分を壊してから投げる。塊を返すのは、ここ（確保した人）
      throw;
    }
    adopt(fresh, new_cap);
  }

 private:
  T* data_ = nullptr;
  std::size_t size_ = 0;
  std::size_t capacity_ = 0;

  void relocate_into(T* fresh) {
    // 古い塊の要素を、新しい塊 fresh の同じ位置に作る（古い要素は、まだ壊さない。壊すのは adopt）。
    // 例外が出たら、fresh に作った分を壊してから投げ直す。fresh 自体は返さない（確保した呼び出し元が返す）。
    //
    // std::move_if_noexcept: T のムーブが noexcept ならムーブを、そうでなくコピーできるならコピーを選ぶ。
    // ムーブの途中で例外が出ると、もう移した要素は元に戻せない（戻すのにもムーブが要り、それも投げうる）ので、
    // 強い例外保証（失敗したら元のまま）を守れない。コピーなら、元はそのまま残っているので、作った分を壊すだけでよい。
    //
    //   例: 要素 3 つをコピーで移す途中、[2] のコピーで例外
    //   新しい塊  [0] 作った  [1] 作った  [2] 失敗   → [1]・[0] を壊して、例外を投げ直す
    //   古い塊    [0] [1] [2] そのまま              → Vec は元のまま（強い例外保証）
    std::size_t built = 0;
    try {
      for (; built < size_; ++built) ::new (static_cast<void*>(fresh + built)) T(std::move_if_noexcept(data_[built]));
    } catch (...) {
      while (built > 0) fresh[--built].~T();
      throw;
    }
  }

  void adopt(T* fresh, std::size_t new_cap) noexcept {
    // 新しい塊に移し終えた: 古い要素を壊し、古い塊を返し、新しい塊を持つ
    for (std::size_t i = 0; i < size_; ++i) data_[i].~T();
    ::operator delete(data_);
    data_ = fresh;
    capacity_ = new_cap;
  }

  template <typename... Args>
  T& grow_and_emplace(std::size_t new_cap, Args&&... args) {
    // 1. 新しい塊を確保し、2. 新しい要素を先に作り（自分の要素を渡されても安全）、3. 古い要素を移す。
    T* fresh = static_cast<T*>(::operator new(new_cap * sizeof(T)));
    T* slot;
    try {
      slot = ::new (static_cast<void*>(fresh + size_)) T(std::forward<Args>(args)...);
    } catch (...) {
      ::operator delete(fresh);
      throw;
    }
    try {
      relocate_into(fresh);
    } catch (...) {
      // 移す途中で失敗: 2 で作った新しい要素も壊し、塊を返す。古い要素は手つかずなので、Vec は元のまま
      slot->~T();
      ::operator delete(fresh);
      throw;
    }
    adopt(fresh, new_cap);
    ++size_;
    return *slot;
  }
};

#endif
