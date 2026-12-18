// p28-cpp_containers のテスト。同じテストを、自作の Vec と std::vector の両方に流す（テストが標準の動きを正しく
// 表していることを、std::vector で先に確かめる）。Unique は std::unique_ptr と性質を比べる。
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "unique.hpp"
#include "vec.hpp"

static int g_pass, g_fail;
#define CHECK(name, cond)                                          \
  do {                                                             \
    if (cond) {                                                    \
      ++g_pass;                                                    \
      std::printf("  OK   %s\n", name);                            \
    } else {                                                       \
      ++g_fail;                                                    \
      std::printf("  FAIL %s（%s:%d）\n", name, __FILE__, __LINE__); \
    }                                                              \
  } while (0)

// 生成・コピー・ムーブ・破棄の回数を数える型。copies_until_throw が 0 になったコピーで例外を投げる。
struct Counts {
  int live = 0, copies = 0, moves = 0, constructed = 0, destroyed = 0;
  int copies_until_throw = -1;
};
static Counts g;
static void reset_counts() { g = Counts{}; }

template <bool NoexceptMove>
struct Tracked {
  int value;
  explicit Tracked(int v) : value(v) { ++g.live, ++g.constructed; }
  Tracked(const Tracked& o) : value(o.value) {
    if (g.copies_until_throw == 0) throw std::runtime_error("copy failed");
    if (g.copies_until_throw > 0) --g.copies_until_throw;
    ++g.live, ++g.copies;
  }
  Tracked(Tracked&& o) noexcept(NoexceptMove) : value(o.value) {
    o.value = -1;
    ++g.live, ++g.moves;
  }
  Tracked& operator=(const Tracked&) = default;
  ~Tracked() { --g.live, ++g.destroyed; }
};
using Tracker = Tracked<true>;        // ムーブが noexcept
using MayThrowMove = Tracked<false>;  // ムーブが noexcept でない（例外を投げうる、と宣言している）

template <template <typename...> class V>
static void container_tests(const char* label) {
  std::printf("--- %s\n", label);
  char name[160];

  // 1. 100 個を入れる: 値・数・容量の伸び方（2 倍ずつ: 1, 2, 4, …, 128）
  {
    V<int> v;
    std::vector<std::size_t> caps;
    for (int i = 0; i < 100; ++i) {
      v.push_back(i * 3);
      if (caps.empty() || caps.back() != v.capacity()) caps.push_back(v.capacity());
    }
    bool values = v.size() == 100 && v[0] == 0 && v[99] == 297;
    bool doubling = caps.size() == 8 && caps[0] == 1 && caps[7] == 128;
    std::snprintf(name, sizeof name, "%s: 100 個の値と、容量 1→2→4→…→128", label);
    CHECK(name, values && doubling);
  }

  // 2. 生成と破棄の数がそろう（最後に生きている Tracker は 0）
  {
    reset_counts();
    {
      V<Tracker> v;
      for (int i = 0; i < 50; ++i) v.emplace_back(i);
      v.pop_back();
    }
    std::snprintf(name, sizeof name, "%s: 生成と破棄の数がそろう（生きているもの 0）", label);
    CHECK(name, g.live == 0);
  }

  // 3. ムーブが noexcept なら、伸びるときはムーブで移す（コピー 0 回）
  {
    reset_counts();
    V<Tracker> v;
    for (int i = 0; i < 8; ++i) v.emplace_back(i);  // 容量 1, 2, 4, 8 と伸び、移すのは 1+2+4 = 7 回
    std::snprintf(name, sizeof name, "%s: noexcept のムーブなら、伸長はムーブ 7 回・コピー 0 回", label);
    CHECK(name, g.copies == 0 && g.moves == 7);
  }

  // 4. ムーブが noexcept でなければ、伸びるときはコピーで移す（std::move_if_noexcept）
  {
    reset_counts();
    V<MayThrowMove> v;
    for (int i = 0; i < 8; ++i) v.emplace_back(i);
    std::snprintf(name, sizeof name, "%s: noexcept でないムーブなら、伸長はコピー 7 回・ムーブ 0 回", label);
    CHECK(name, g.copies == 7 && g.moves == 0);
  }

  // 5. 強い例外保証: 伸長の途中のコピーで例外が出たら、中身は元のまま（数も値も）。作りかけは全部壊される
  {
    reset_counts();
    bool threw = false, unchanged = false;
    {
      V<MayThrowMove> v;
      for (int i = 0; i < 4; ++i) v.emplace_back(i * 10);  // 容量 4・満杯
      g.copies_until_throw = 2;                             // 次の伸長で、3 つ目のコピーが投げる
      try {
        v.emplace_back(40);
      } catch (const std::runtime_error&) {
        threw = true;
      }
      g.copies_until_throw = -1;
      unchanged = v.size() == 4 && v.capacity() == 4 && v[0].value == 0 && v[3].value == 30;
    }
    std::snprintf(name, sizeof name, "%s: 伸長の途中で例外が出ても、元のまま（強い例外保証）・漏れなし", label);
    CHECK(name, threw && unchanged && g.live == 0);
  }

  // 6. 自分の要素を渡す（v.push_back(v[0])）: 伸長と重なっても正しい値が入る
  {
    V<Tracker> v;
    for (int i = 0; i < 4; ++i) v.emplace_back(i + 100);  // 容量 4・満杯
    v.push_back(v[0]);                                     // v[0] は伸長で移される要素
    std::snprintf(name, sizeof name, "%s: v.push_back(v[0]) が伸長と重なっても、正しい値（100）", label);
    CHECK(name, v.size() == 5 && v[4].value == 100 && v[0].value == 100);
  }

  // 7. コピーは別物（深いコピー）。ムーブは中身を移し、要素を作らない
  {
    V<int> a;
    for (int i = 0; i < 5; ++i) a.push_back(i);
    V<int> b = a;
    b[0] = 99;
    bool deep = a[0] == 0 && b[0] == 99 && b.size() == 5;
    V<int> c = std::move(b);
    bool moved = c.size() == 5 && c[0] == 99;
    a = a;  // 自分への代入
    bool self = a.size() == 5 && a[4] == 4;
    std::snprintf(name, sizeof name, "%s: コピーは別物、ムーブは中身を移す、自分への代入も正しい", label);
    CHECK(name, deep && moved && self);
  }

  // 8. at は範囲外で std::out_of_range
  {
    V<int> v;
    v.push_back(1);
    bool threw = false;
    try {
      (void)v.at(1);
    } catch (const std::out_of_range&) {
      threw = true;
    }
    std::snprintf(name, sizeof name, "%s: at の範囲外は std::out_of_range", label);
    CHECK(name, threw);
  }

  // 9. emplace_back はその場で作る（生成 1 回、コピー・ムーブ 0 回。容量は先に確保）
  {
    V<Tracker> v;
    v.reserve(4);
    reset_counts();
    v.emplace_back(7);
    std::snprintf(name, sizeof name, "%s: emplace_back は、その場で 1 回作るだけ", label);
    CHECK(name, g.constructed == 1 && g.copies == 0 && g.moves == 0);
  }

  // 10. ムーブだけできる型も入れられる（中の Unique が全部 delete される）
  {
    reset_counts();
    {
      V<std::unique_ptr<Tracker>> v;
      for (int i = 0; i < 20; ++i) v.push_back(std::make_unique<Tracker>(i));
    }
    std::snprintf(name, sizeof name, "%s: ムーブだけの型（unique_ptr）を入れ、全部解放される", label);
    CHECK(name, g.live == 0);
  }
}

// std::vector は template <class T, class Alloc>。Vec と同じ形で渡せるように包む
template <typename T, typename...>
using StdVector = std::vector<T>;

int main() {
  container_tests<StdVector>("std::vector");
  container_tests<Vec>("Vec");

  std::printf("--- Unique\n");
  // 11. ムーブで持ち主が移る。移された側は空。片方だけが delete する
  reset_counts();
  {
    Unique<Tracker> a = make_unique_ptr<Tracker>(5);
    Unique<Tracker> b = std::move(a);
    CHECK("ムーブで持ち主が移り、元は空", !a && b && b->value == 5 && g.live == 1);
    b = make_unique_ptr<Tracker>(6);  // 古い方（5）が delete される
    CHECK("ムーブ代入で、古いものが delete される", g.live == 1 && b->value == 6);
    // 自分へのムーブ代入。直接 b = std::move(b) と書くと gcc が警告する（-Wself-move）。実際のコードでは、
    // 別名（参照・ポインタ）を通して、気づかずに起きる
    Unique<Tracker>& alias = b;
    b = std::move(alias);
    CHECK("自分へのムーブ代入でも壊れない", g.live == 1 && b && b->value == 6);
  }
  CHECK("持ち主のデストラクタで delete される（生きているもの 0）", g.live == 0);

  // 12. release は delete しない（持ち主が呼び出し元に移る）。reset で delete
  reset_counts();
  {
    Unique<Tracker> a = make_unique_ptr<Tracker>(1);
    Tracker* raw = a.release();
    CHECK("release は delete しない", !a && g.live == 1);
    a.reset(raw);
    a.reset();
    CHECK("reset() で delete する", g.live == 0 && !a);
  }

  // 13. 型の性質: コピーできず、ムーブは noexcept、大きさはポインタ 1 つ（std::unique_ptr と同じ）
  CHECK("コピーできない（std::unique_ptr と同じ）",
        !std::is_copy_constructible_v<Unique<int>> && !std::is_copy_constructible_v<std::unique_ptr<int>>);
  CHECK("ムーブは noexcept", std::is_nothrow_move_constructible_v<Unique<int>> && std::is_nothrow_move_assignable_v<Unique<int>>);
  CHECK("大きさはポインタ 1 つ（std::unique_ptr と同じ）",
        sizeof(Unique<int>) == sizeof(int*) && sizeof(std::unique_ptr<int>) == sizeof(int*));
  CHECK("Vec のムーブも noexcept（Vec<Vec<T>> の伸長でムーブされる）", std::is_nothrow_move_constructible_v<Vec<int>>);

  // 14. 例外で関数を抜けても、Unique は delete する（スタックの巻き戻し）
  reset_counts();
  try {
    Unique<Tracker> a = make_unique_ptr<Tracker>(1);
    throw std::runtime_error("leave");
  } catch (const std::runtime_error&) {
  }
  CHECK("例外で抜けても delete される", g.live == 0);

  std::printf("p28-cpp_containers: %d/%d cases passed\n", g_pass, g_pass + g_fail);
  return g_fail == 0 ? 0 : 1;
}
