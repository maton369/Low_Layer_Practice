# 01-5 解説: AVL 木、Rust の BTreeMap、連番の ID で遅くなる二分探索木、Redis のスキップリスト

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 01-5、数値は `RESULTS.md` の 01-5。

---

## 1. Build: `exercises/01-5-avl/src/lib.rs`

### 挿入と平衡化

```rust
fn insert_node(n: Link<K, V>, k: K, v: V, old: &mut Option<V>) -> Box<Node<K, V>> {
    let Some(mut n) = n else { return 新しい葉 };
    match k.cmp(&n.key) {
        Less => n.left = Some(insert_node(n.left.take(), k, v, old)),
        Greater => n.right = Some(insert_node(n.right.take(), k, v, old)),
        Equal => { 値を置き換える; return n; }
    }
    rebalance(n)   // 戻りながら、通ったノードの高さを更新し、崩れていれば回転する
}
```

- 部分木の所有権を `take()` で取り出し、新しい部分木を受け取って付け直す。Rust の `Option<Box<Node>>` で親へのポインタを持たずに書ける形。
- 再帰の深さは木の高さ（100 万件で 24）なので、スタックは溢れない。Investigate の平衡化しない木では、同じ書き方が深さ n の再帰になる。

### 回転の 4 通り（`rebalance`）

| 崩れ方（balance = 右の高さ − 左の高さ） | 子の傾き | 操作 |
|---|---|---|
| 左が 2 高い（< −1） | 左の子が左に傾く・平ら | 右回転 1 回 |
| 左が 2 高い | 左の子が右に傾く（> 0） | 左の子を左回転してから、右回転 |
| 右が 2 高い（> 1） | 右の子が右に傾く・平ら | 左回転 1 回 |
| 右が 2 高い | 右の子が左に傾く（< 0） | 右の子を右回転してから、左回転 |

2 段目の「子の傾きが逆」の場合に 1 回だけ回すと、反対側に 2 高い形になるだけで直らない。先に子を回して、同じ向きの傾きにそろえる。

### テスト

- 10 万件を昇順に挿入し、2 のべき乗の件数ごとに不変条件（BST の順序、高さの値、AVL 条件、件数）を検査した。最終的な高さは 17（上限 1.44 log₂ n ≈ 23.9 以下）。
- `BTreeMap` と 20 万回のランダム操作で比べ、最後に中順の走査がキーの昇順と一致することを確かめた。
- 範囲走査を `BTreeMap::range` と比べた（空の範囲、全体、逆向きの範囲を含む）。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | `range` は結果を一度 `Vec` に集めてから返す。件数が多いと一時的なメモリが要る。`iter` と同じく明示的なスタックで遅延評価にできる |
| 改善すべき | 削除がない。実務の順序付きマップには必要（回転の考え方は同じ。削除した位置から根まで `rebalance` する） |
| 任意 | 各ノードが `height: usize`（8 バイト）を持つ。高さは 64 未満なので `u8` で足りる。AVL では差（−1・0・+1）だけを 2 ビットで持つ実装もある |
| 問題なし | 平衡化（不変条件の検査で確認）、所有権の扱い（`unsafe` なし）、走査の順序 |

---

## 2. Read: Rust の `BTreeMap`（`alloc/src/collections/btree/`、Rust 1.100.1）

### なぜ二分探索木ではないか（`map.rs` の doc コメント）

- 「In theory, a binary search tree (BST) is the optimal choice for a sorted map, as a perfectly balanced BST performs the theoretical minimum number of comparisons necessary to find an element (log₂n). However, in practice the way this is done is *very* inefficient for modern computer architectures. In particular, every element is stored in its own individually heap-allocated node. This means that every single insertion triggers a heap-allocation, and every comparison is a potential cache-miss due to the indirection.」
- 「A B-Tree instead makes each node contain B-1 to 2B-1 elements in a contiguous array. By doing this, we reduce the number of allocations by a factor of B, and improve cache efficiency in searches. However, this does mean that searches will have to do *more* comparisons on average.」
- 「Currently, our implementation simply performs naive linear search. ... Using linear search, searching for a random element is expected to take B * log(n) comparisons, which is generally worse than a BST. In practice, however, performance is excellent.」

予測 4（`BTreeMap` が AVL より約 3 倍速い）は、この説明どおりの結果。比較の回数では AVL が少ないが、メモリの読み方で `BTreeMap` が勝つ。

### ノードの形（`node.rs`）

```rust
const B: usize = 6;                       // CAPACITY = 2 * B - 1 = 11

struct LeafNode<K, V> {
    parent: Option<NonNull<InternalNode<K, V>>>,
    parent_idx: MaybeUninit<u16>,
    len: u16,
    keys: [MaybeUninit<K>; CAPACITY],     // キーは連続した配列
    vals: [MaybeUninit<V>; CAPACITY],     // 値はキーとは別の配列
}

struct InternalNode<K, V> {
    data: LeafNode<K, V>,
    edges: [MaybeUninit<BoxedNode<K, V>>; 2 * B],   // 子へのポインタ
}
```

- キーと値を別の配列に分けている。ノードの中を検索するときはキーだけを読むので、値が大きくてもキーの配列はキャッシュラインに詰まる（00-4 の SoA）。
- 葉と内部ノードで型を分け、葉には子へのポインタの領域がない。ほとんどの要素は葉にあるので、メモリを節約できる。
- ファイル先頭のコメント: 理想は高さを型に持つ `Node<K, V, height>` だが、「Since Rust doesn't actually have dependent types and polymorphic recursion, we make do with lots of unsafety.」標準ライブラリでも、型で表せない不変条件は `unsafe` とコメントで守っている。

### ノードの中の検索（`search.rs` の `find_key_index`）

```rust
for (offset, k) in keys[start_index..].iter().enumerate() {
    match key.cmp(k.borrow()) {
        Ordering::Greater => {}
        Ordering::Equal => return IndexResult::KV(start_index + offset),
        Ordering::Less => return IndexResult::Edge(start_index + offset),   // この子へ降りる
    }
}
```

先頭から順に比べる線形探索。最大 11 個なので、二分探索の分岐の予測失敗より、順に読むほうが速いという判断（doc コメント）。

---

## 3. Investigate: 本番だけ、データが増えるほど注文の登録と検索が遅くなる

`experiments/01-5/go/bst/`。

### 症状

注文 ID から注文を引くメモリ上の索引（範囲検索のために map ではなく二分探索木）。開発環境では 4 万件で検索 1 件 197 ns だったが、本番では 43,201 ns。件数を 1000 → 1 万 → 4 万と増やすと、本番の検索は 822 → 11,881 → 43,201 ns と、件数にほぼ比例して増えた。

### 仮説と検証

1. **本番のマシンが遅い**: 同じマシンで、開発のテストデータ（ランダムな ID）と本番の ID（採番された連番）を入れ替えて再現した。ID の性質だけで差が出た。
2. **木の形が違う**: 高さを数えた。ランダムな ID では 36（log₂ 40000 ≈ 15.3 の 2.4 倍）、連番の ID では **40,000**。
3. **なぜ連番で高さ n になるか**: 平衡化しない BST は、新しいキーを、比較で辿り着いた葉の位置に付けるだけ。連番は毎回これまでの最大より大きいので、常に右端に付き、木は右にだけ伸びる連結リストになる。検索は O(n) のポインタ追跡になる（01-2 の連結リストと同じ）。

高さを数える関数も、再帰で書くと連番の木では深さ 4 万の再帰になる。Go の goroutine のスタックは伸びるので止まらないが、C のように固定長のスタックではスタックオーバーフローになりうる。今回は明示的なスタックで数えた。

### 修正

- treap（乱数の優先度でヒープ条件も保つ）に変えた。木の形が挿入の順序ではなく乱数で決まるので、連番の 4 万件でも高さ 32、検索 60 ns。
- 他の選択肢: 赤黒木・AVL 木（決定的に O(log n)）、B-tree（Rust なら `BTreeMap`、Go なら外部のライブラリ）、範囲検索が少なく更新が少ないならソート済みの slice。

### 再発防止

- テストデータの分布を本番に合わせる。ランダムな ID だけのテストでは、この問題は見えない（01-3 のハッシュと同じ教訓）。
- 平衡化しない二分探索木を本番のコードに置かない。順序付きのマップが要るなら、標準・定番の実装を使う。
- 件数を変えた計測で、時間が件数にどう比例するかを見る。O(log n) のはずが O(n) で増えていれば、構造が崩れている。

---

## 4. Step 8: 実務の議論を読む（Redis がスキップリストを選んだ理由）

Hacker News のスレッド「The Skip list」（2010-03-06）での、Redis の作者 antirez の返信: https://news.ycombinator.com/item?id=1171423

- 質問（ntoshev）: 「Is there any particular reason you chose skip list instead of btrees except for simplicity? Skip lists consume more memory in pointers and are generally slower than btrees because of poor memory locality so traversing them means lots of cache misses.」
- antirez の返信:
  1. 「They are not very memory intensive. It's up to you basically. Changing parameters about the probability of a node to have a given number of levels will make then _less_ memory intensive than btrees.」
  2. 「A sorted set is often target of many ZRANGE or ZREVRANGE operations, that is, traversing the skip list as a linked list. With this operation the cache locality of skip lists is at least as good as with other kind of balanced trees.」
  3. 「They are simpler to implement, debug, and so forth. For instance thanks to the skip list simplicity I received a patch (already in Redis master) with augmented skip lists implementing ZRANK in O(log(N)). It required little changes to the code.」

**01-5 との対応**:
- 質問者の指摘（ポインタが多く、キャッシュミスが多い）は、§2 の `BTreeMap` の doc コメントや予測 4 と同じ論点。
- antirez は、ランダムな検索の速さではなく、Redis のソート済み集合の主な使われ方（範囲の走査）と、実装・機能追加の単純さで選んだ。ランダムな検索のキャッシュミスについては直接は答えていない。
- 「どのデータ構造が最良か」は、操作の比率（検索・範囲走査・更新）と、保守するコードの量で決まる。

確認した資料: https://news.ycombinator.com/item?id=1171423（2026-12-17）。最初に予定した Alexis Beingessner の記事「Rust Collections Case Study: BTreeMap」は、検索結果の URL（https://cglab.ca/~abeinges/blah/rust-btree-case）が 404 で読めなかったので、`BTreeMap` の設計は標準ライブラリの doc コメント（§2）で確かめた。
