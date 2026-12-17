# 01-4 解説: 二分ヒープ、Go の pdqsort とタイマー、NaN で崩れるランキング

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 01-4、数値は `RESULTS.md` の 01-4。

---

## 1. Build: `exercises/01-4-heap/src/lib.rs`

### 下げる操作（sift_down）

```rust
let left = 2 * i + 1;
if left >= end { return; }                  // 子がない（葉）
let right = left + 1;
let child = if right < end && above(&v[right], &v[left]) { right } else { left };  // 比較 1 回
if !above(&v[child], &v[i]) { return; }     // 比較 1 回
v.swap(i, child);
i = child;
```

`above` を引数にして、最小ヒープ（`a < b`）と、ヒープソートで使う最大ヒープ（`a > b`）の両方に使っている。1 段あたり最大 2 回の比較。

### 配列からヒープを作ると O(n) になる理由

葉でない最後の節（位置 n/2 − 1）から根へ向かって、順に下げる。

- 木の下半分（約 n/2 個）は葉で、何もしない
- その上の約 n/4 個は最大 1 段、その上の n/8 個は最大 2 段…
- 合計 ≈ n/4 × 1 + n/8 × 2 + n/16 × 3 + … = n（各段 2 回の比較なので最大約 2n 回）

実測（6.5 万要素）は 1.88n 回だった。1 つずつ push する方法は、降順の入力（毎回根まで上がる）で 14.0n 回 ≈ n log₂ n になった。ランダムな値の push は 2.27n 回で、1 回あたり平均で定数回しか上がらない（多くの値は葉の近くで止まる）。

### 二分探索

```rust
let (mut lo, mut hi) = (0, v.len());   // 不変条件: v[..lo] < x、v[hi..] >= x
while lo < hi {
    let mid = lo + (hi - lo) / 2;
    if v[mid] < *x { lo = mid + 1 } else { hi = mid }
}
lo
```

境界（`hi` が `len` から始まる、`lo = mid + 1`、`hi = mid`）は、不変条件を保つように決まる。テストは `partition_point` と、空・重複・すべて小さい・すべて大きいの組み合わせで比べた。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | 任意の要素の優先度を変える（decrease-key）操作がない。ダイクストラ法（01-6）やタイマーの再設定で必要になる。要素の位置を別に覚える必要がある（Go のタイマーは要素に位置を持たせている） |
| 任意 | `push` は swap で 1 段ずつ上げている。上げる値を一時変数に持ち、親を下にずらしてから最後に 1 回書く方が書き込みが減る（Go の `siftUp` はこの形） |
| 問題なし | ヒープ条件、O(n) の構築（比較回数で確認）、ヒープソート、二分探索の境界 |

---

## 2. Read: Go の pdqsort とタイマーのヒープ、Rust のソートの契約

### Go: `pdqsortOrdered`（`src/slices/zsortordered.go`、Go 1.27.5）

```go
const maxInsertion = 12
for {
    if length <= maxInsertion { insertionSortOrdered(...); return }   // 小さい区間は挿入ソート
    if limit == 0 { heapSortOrdered(...); return }                    // ピボットの失敗が続いたらヒープソート
    if !wasBalanced { breakPatternsOrdered(...); limit-- }            // 偏った分割の後は並びを崩す
    pivot, hint := choosePivotOrdered(data, a, b)
    if hint == decreasingHint { reverseRangeOrdered(...) }           // 降順なら反転する（"The idea came from Rust's implementation."）
    if wasBalanced && wasPartitioned && hint == increasingHint {
        if partialInsertionSortOrdered(data, a, b) { return }        // ほぼ並んでいれば挿入ソートで終える
    }
    if a > 0 && !cmp.Less(data[a-1], data[pivot]) { ... }             // 重複が多い: ピボットと等しい要素をまとめる
    ...
}
```

予測 2（並んだ 100 万要素が 0.58 ms）は Rust の sort で観測した。Go の pdqsort では、この `increasingHint` と `partialInsertionSortOrdered` が同じ目的（並んだ入力を早く終える）の検出をしている。Rust 側の仕組み（driftsort・ipnsort）のソースは読んでいない。予測 1 の素朴なクイックソートの最悪（並んだ入力で O(n²)）を、ピボットの選び方・パターンの崩し・ヒープソートへの切り替えの 3 段階で防いでいる。

Go 1.19 のリリースノート: 「The sorting algorithm has been rewritten to use pattern-defeating quicksort, which is faster for several common scenarios.」

### Go: タイマーのヒープ（`src/runtime/time.go`）

```go
const timerHeapN = 4

func (ts *timers) siftUp(i int) {
	...
	for i > 0 {
		p := int(uint(i-1) / timerHeapN) // parent
		if !tw.less(heap[p]) { break }
		heap[i] = heap[p]                // 親を下にずらす（swap しない）
		i = p
	}
	if heap[i].timer != tw.timer { heap[i] = tw }  // 最後に 1 回だけ書く
}
```

- P（Go の論理プロセッサ）ごとにタイマーのヒープを持つ。`time.Sleep`・`time.After`・`context.WithTimeout` はここに入る。
- 4 分木のヒープ。親は `(i − 1) / 4`。
- 上げるとき、値を一時変数 `tw` に持ち、親を 1 つずつ下にずらし、最後に 1 回だけ書く。Build の swap 版より書き込みが少ない（レビューの「任意」）。

### Rust: `slice::sort_by` の契約（`alloc/src/slice.rs` の doc コメント、Rust 1.100.1）

- 「If the comparison function `compare` does not implement a [total order], the function may panic; even if the function exits normally, the resulting order of elements in the slice is unspecified.」
- 「# Panics — May panic if `compare` does not implement a [total order], or if `compare` itself panics.」
- 「All safe functions on slices preserve the invariant that even if the function panics, all original elements will remain in the slice」（panic しても要素が失われたり重複したりしない）

Rust 1.81 のリリース告知: 新しいソートは「try to detect incorrect implementations of `Ord` ... and will now panic on such cases rather than returning effectively randomly arranged data.」

予測 6 のとおり、検出は「try to」「may panic」で、保証ではない。

---

## 3. Investigate: ある日のランキングだけ、スコアの順に並んでいない

`experiments/01-4/go/nansort/`。

### 症状

店舗をスコアの大きい順に並べるランキング。ほとんどの日は正しいが、ある日だけ順序が崩れた。

```
99 95 94 91 88 85 80 76 72 68 63 33 27 NaN 58 49 41 37 15 12
```

63 の次に 33・27 が来て、その後に 58 が来ている。エラーは出ていない。

### 仮説と検証

1. **ソートが呼ばれていない・途中で止まった**: 先頭の 11 件は正しく並んでいる。違う。
2. **この日のデータだけに何かある**: その日は 1 店舗のスコアが NaN だった（集計の失敗で 0/0）。NaN を普通の値に戻すと正しく並ぶ。
3. **NaN がなぜ他の要素の順序まで壊すか**: 比較関数は `a > b なら −1、a < b なら 1、それ以外は 0`。NaN との比較は `>` も `<` も false なので、**NaN はすべての値と「等しい」** と判定される。

   - 27 と NaN は等しい、NaN と 58 は等しい → 推移律なら 27 と 58 も等しいはずだが、実際は 58 > 27。
   - ソートは推移律を前提に、比較していない組の順序を推論して比較を省く。前提が崩れると、比較していない組の順序が保証されない。

Go の `slices.SortFunc` のドキュメント: 「SortFunc requires that cmp is a strict weak ordering.」守らないとどうなるかは書かれていない。今回は黙って崩れた。

### 他の言語ではどうなるか（Rust、`rust/nan_sort.rs`）

| 書き方 | 結果 |
|---|---|
| `b.partial_cmp(a).unwrap()` | NaN との比較で None → panic（`called Option::unwrap() on a None value`） |
| `b.partial_cmp(a).unwrap_or(Ordering::Equal)` | Go と同じく NaN がすべてと等しくなる。20 要素では崩れ、1000・10 万要素ではたまたま並んだ。panic しなかった |
| `b.total_cmp(a)` | IEEE 754 の全順序（00-2 で読んだ）。正の NaN が最大として先頭に来て、残りは正しく並んだ |

Rust では f64 が `Ord` を実装していない（NaN があるので全順序にならない）ため、`v.sort()` はコンパイルできない。型が問題を表に出し、どう扱うかを書かせる。

### 根本原因と修正

- 原因: 比較関数が strict weak ordering ではなかった（NaN がすべてと等しくなる）。
- 修正（Go）: `cmp.Compare(b.score, a.score)`。`cmp.Compare` は NaN を他のどの値より小さいとして扱う全順序なので、大きい順では NaN が末尾に来る。`slices.Sort` のドキュメントも「When sorting floating-point numbers, NaNs are ordered before other values.」
- より良い修正: NaN はランキングに入れるべき値ではない。集計の段階で失敗を検出し、ランキングから除くかエラーにする（00-2 の「外部から来た float は検査する」）。

### 再発防止

- 比較関数を手で書かず、`cmp.Compare`（Go）・`total_cmp`（Rust）を使う。
- ソート後に「並んでいるか」を検査するテストやアサーションを入れる。NaN・重複・空を含むデータで試す。
- 今回、最初に書いた検査関数は NaN を含む隣り合う組を飛ばしていて、崩れた結果を「並んでいる」と判定した（RESULTS の訂正）。検査も、NaN を除いた残り全体が並んでいるかで判定する。

---

## 4. Step 8: 実務の記事を読む（「ほぼすべての二分探索とマージソートは壊れている」）

Joshua Bloch「Extra, Extra - Read All About It: Nearly All Binary Searches and Mergesorts are Broken」（Google Research Blog、2006-06-02）

- `java.util.Arrays.binarySearch` の実装に `int mid = (low + high) / 2;` という行があった。low + high が int の最大値（2^31 − 1）を超えると負に折り返し、2 で割っても負のまま。Java では `ArrayIndexOutOfBoundsException`、C では範囲外のアクセスになる。
- 「This bug can manifest itself for arrays whose length (in elements) is 2^30 or greater (roughly a billion elements).」配列が約 10 億要素を超えるまで表に出ない。
- JDK のこの実装は「lying in wait for nine years or so」、Programming Pearls（Bentley）が証明して検証した二分探索も同じ誤りを含み「escaped detection for two decades」。
- 修正案: `int mid = low + ((high - low) / 2);`、または `int mid = (low + high) >>> 1;`（符号なし右シフト）。C/C++ 向けの案は、後の追記（2008-02-17）で「符号付きのあふれは C99 で未定義動作なので、標準は保証しない」と指摘された。
- 「The binary-search bug applies equally to mergesort, and to other divide-and-conquer algorithms.」「The key lesson was to carefully consider the invariants in your programs.」

**01-4 との対応**: Build の `lower_bound` は `lo + (hi - lo) / 2` で書いた。Rust の usize と Vec の長さ（`isize::MAX` 以下）では lo + hi はあふれないが、添字を i32 で持つ言語やコードでは同じ不具合が起きる。00-1 の「整数は決まった幅のビット列」が、教科書の証明済みのアルゴリズムでも見落とされた例。

ここから言えること:
- 「証明した」「テストした」は、前提（int の幅に上限がない）の範囲でだけ正しい。テストのデータが十分大きくないと見つからない。
- 不具合は、入力の大きさが現実に届いたとき（10 億要素の配列を扱えるメモリが普及したとき）に初めて表に出た。

確認した資料: https://research.google/blog/extra-extra-read-all-about-it-nearly-all-binary-searches-and-mergesorts-are-broken/、https://go.dev/doc/go1.19、https://blog.rust-lang.org/2024/09/05/Rust-1.81.0/、https://pkg.go.dev/slices（2026-12-17）。
