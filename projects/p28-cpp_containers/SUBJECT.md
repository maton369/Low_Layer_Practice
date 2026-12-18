# p28-cpp_containers: C++ の所有権とコンテナ

元のカリキュラムのモジュール cpp_bridge を、projects の形（仕様 → 前提の資料 → 解答を読む）に移した課題（2026-12-18 の学習者の指示。`projects/README.md`）。

**状態: 解答あり**（入門: `docs/cpp_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き）。

## 目的

C で手で管理していた確保と解放を、C++ の RAII・ムーブ・スマートポインタでどう表すかを、vector と unique_ptr を自作して学ぶ。CS144（p29）と BusTub（p30〜）の前提。

## 前提と言語

- 前提: p01、p06、00〜03
- 言語: C++20（標準ライブラリだけ。ヘッダだけで書く）

## 仕様

- `include/vec.hpp` の `Vec<T>`: 既定・コピー・ムーブのコンストラクタと代入、`push_back`・`emplace_back`・`pop_back`・`clear`・`reserve`・`size`・`capacity`・`operator[]`・`at`（範囲外で `std::out_of_range`）・`begin`・`end`
  - 容量は 0 → 1 → 2 → 4 … と 2 倍で伸ばす
  - 伸ばすとき、要素のムーブが noexcept ならムーブ、そうでなければコピーで移す
  - 伸ばす途中で例外が出たら、元のまま（強い例外保証）
  - `v.push_back(v[0])` が伸長と重なっても正しい
  - ムーブは noexcept
- `include/unique.hpp` の `Unique<T>`: コピー不可、ムーブ（noexcept）、`get`・`release`・`reset`・`*`・`->`・`bool`、`make_unique_ptr`。大きさはポインタ 1 つ

## 完了条件

- `make test` がすべて通る（ASan・UBSan 付き）
- 下の問いに答えられる

## テスト

`tests/test_containers.cpp`（31 項目）。生成・コピー・ムーブ・破棄の回数を数える型で確かめる。Vec の 10 項目は、同じテストを `std::vector` にも流して、テストが標準の動きを表していることを確かめる。Unique は `std::unique_ptr` と性質を比べる。

`make validate` はスターターで失敗することを、`tests/mutants.sh` は解答にわざと誤りを入れた 6 つの版がそれぞれ失敗することを確かめる。

## 説明できるか

1. コピーとムーブの違いを、どの箱の所有者が変わるかで説明する
2. vector が伸びるとき、要素のムーブコンストラクタが noexcept でないと何が起きるか（`docs/cpp_basics.md` 3 節の観測）
3. `v.push_back(v[0])` で、新しい要素を先に作らなければならないのはなぜか
4. Unique のコピーを禁止しないと、何が起きるか
5. unique_ptr を値で関数に渡すのは、生のポインタを渡すのと同じ費用か（4 節の機械語）

## 発展

- `insert`・`erase`（途中への挿入と削除。要素をずらすときの例外保証）
- アロケータを引数にする（BusTub のバッファプールの前提）
- `shared_ptr` を作る（参照の数を atomic で数える。p10・p24 とつなぐ）

## 参考

- cppreference: `std::vector`、`std::unique_ptr`、`std::move_if_noexcept`
- libstdc++ 15 の `bits/vector.tcc`（`_M_realloc_append`）
