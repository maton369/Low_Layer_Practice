# 01-6 解説: CSR のグラフと探索、Go のモジュール解決と import の循環、ひし形の依存の誤検出

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 01-6、数値は `RESULTS.md` の 01-6。

---

## 1. Build: `exercises/01-6-graph/src/lib.rs`

### CSR の作り方（計数ソート）

```rust
for &(u, v, _) in edges { offsets[u + 1] += 1; }        // ① 頂点ごとの辺の数
for i in 0..n { offsets[i + 1] += offsets[i]; }          // ② 累積和 → 各頂点の開始位置
let mut next = offsets.clone();
for &(u, v, w) in edges { targets[next[u]] = v; ...; next[u] += 1; }   // ③ 置く
```

頂点 v の辺は `targets[offsets[v]..offsets[v + 1]]`。全体で割り当ては 3 回（offsets・targets・weights）。`Vec<Vec>` では頂点ごとに 1 回（100 万頂点なら 100 万回）。

### Dijkstra の lazy deletion

```rust
while let Some(Reverse((d, v))) = heap.pop() {
    if dist[v].is_some_and(|best| d > best) { continue; }   // 古い組を捨てる
    for (w, cost) in self.edges(v) {
        let nd = d.checked_add(cost).expect("path weight overflows u64");
        if dist[w].is_none_or(|cur| nd < cur) { dist[w] = Some(nd); heap.push(Reverse((nd, w))); }
    }
}
```

- std の `BinaryHeap` は最大ヒープなので `Reverse` で最小ヒープにする（01-4）。
- 01-4 のレビューで挙げた「decrease-key がない」問題を、古い組を残して取り出し時に捨てることで避けている。

### Kahn のトポロジカルソート

入次数 0 の頂点をキューに入れ、取り出すたびにその辺の先の入次数を 1 減らす。最後まで入次数が 0 にならない頂点は、循環の上にあるか、循環から辿れる頂点。テストでは 1→2→3→1 の循環で `stuck = [1, 2, 3, 4]` になった（4 は循環の先）。

### ベンチマークの比べ方の誤り

最初のベンチマークでは、CSR の `Graph::bfs` が `Vec<Vec>` の BFS より遅く見えた（232.5 ms 対 185.4 ms）。

調べると、比べている処理が違った:
- `Graph::bfs` は `edges()` で隣接頂点と重み（u64、800 万本で 64 MB）の両方を読み、距離を `Option<usize>`（16 バイト × 100 万）に書く
- `Vec<Vec>` 版は隣接頂点だけを読み、訪問済みを bool（1 バイト）で持つ

重みを読まない `neighbors()` を足し、同じ条件の CSR 版（`bfs_csr`）で比べ直すと、CSR 145〜219 ms、`Vec<Vec>` 160〜187 ms で、差は小さかった（3 回中 2 回は CSR が速い）。

教訓: 「データ構造 A と B の比較」のつもりで、読み書きするデータの量（ここでは 64 MB の重み）まで違っていた。比較の前に、両方が同じ仕事をしているかを確かめる（`AGENTS.md` §4 の「処理内容をそろえる」）。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | `bfs` が重みまで読む（上記）。BFS は `neighbors()` を使うべき。修正すると、既存のテストはそのまま通るはず（未実施） |
| 改善すべき | `dijkstra` は辺の重みの合計があふれると panic する。外部から来る重みなら、上限を検査して Result で返す |
| 任意 | 経路そのもの（どの頂点を通ったか）を返さない。前の頂点を配列に記録すれば復元できる |
| 問題なし | CSR の構築（O(V + E)）、lazy deletion、Kahn による循環の検出（ひし形は循環にしない） |

---

## 2. Read: Go のモジュール解決と import の循環（Go 1.27.5）

### Minimal Version Selection（`src/cmd/go/internal/mvs/mvs.go`）

```go
// Explore work graph in parallel in case reqs.Required
// does high-latency network operations.
var work par.Work[module.Version]
for _, target := range targets { work.Add(target) }
work.Do(10, func(m module.Version) {
    required, err = reqs.Required(m)     // m の go.mod を読み、直接の依存を得る（ネットワークを使うことがある）
    ...
    g.Require(m, required)               // 依存グラフに辺を追加
    for _, r := range required { work.Add(r) }   // 依存先を探索の対象に追加
})
...
// The final list is the minimum version of each module found in the graph.
list := g.BuildList()
```

- 依存グラフの到達可能な頂点を全部たどる探索（Step 8 の「following arrows」）。`work.Add` は同じモジュールを 2 回処理しない（訪問済みの管理）。そのため、モジュールの依存が循環していても止まる。
- 探索の順序は BFS でも DFS でもなく、10 並列のワーカー（`work.Do(10, ...)`）。各モジュールの go.mod の取得がネットワークの待ちになるので、待ちを重ねるために並列にしている（コメント）。到達できる頂点の集合は順序に依らないので、並列にしても結果は同じ。
- エラーがあれば、`g.FindPath` で対象からエラーのモジュールまでの最短経路を求め、エラーメッセージに使う（BFS の使いどころ）。

### import の循環（`src/cmd/go/internal/load/pkg.go` の `reusePackage`）

```go
// We use p.Internal.Imports==nil to detect a package that
// is in the midst of its own loadPackage call
// (all the recursion below happens before p.Internal.Imports gets set).
if p.Internal.Imports == nil {
    p.Error = &PackageError{ ImportStack: stk.Copy(), Err: errors.New("import cycle not allowed"), ... }
}
```

- パッケージの読み込みは再帰で、すでに読んだパッケージは再利用する（`reusePackage`）。
- 再利用しようとしたパッケージの `Internal.Imports` がまだ nil なら、そのパッケージは「読み込みの途中」= 今の経路の上にある（gray）。そこに戻ってきたので循環。読み込みが終わったパッケージ（black）なら、単なる合流で、循環ではない。
- 三色の gray と black を、専用の色の変数ではなく「フィールドがまだ設定されていないか」で表している。エラーには経路（`ImportStack`）を付ける。

Investigate の誤り（「訪れたことがある = 循環」）は、この gray と black の区別をしなかったことに当たる。

---

## 3. Investigate: 循環依存はないのに「循環依存がある」と報告される

`experiments/01-6/go/deps/`。

### 症状

パッケージの依存関係に循環がないかを検査するツール。一直線の依存のプロジェクトでは「循環なし」だが、別のプロジェクトでは「循環あり: app -> db -> log」と報告された。db は log に依存しているが、log は何にも依存していない。

### 仮説と検証

1. **データが壊れている**: 依存の定義を確かめると、`app → http, db`、`http → log`、`db → log`、log は依存なし。循環はない。
2. **どこで「循環」と判断したか**: 元のコードは、深さ優先探索で `visited[n]` が true の頂点に着いたら循環とする。
   - app → http → log の順に訪れ、log と http を visited にする
   - 戻って app → db → log。log はすでに visited → 「循環」
3. **原因**: 「訪れたことがある」には 2 つの意味がある。今の経路の上にある（循環）と、別の経路で調べ終わった（合流）。2 つの依存先が同じパッケージを共有するひし形の依存は後者で、実際のプロジェクトでは普通に現れる（ロギングや設定のパッケージ）。

報告された経路 `app -> db -> log` も誤っている。log から app や db に戻る辺はない。経路を見れば「循環になっていない」と分かるので、エラーメッセージに経路を出すことは調査に役立った。

### 修正

三色の DFS に変えた。log は http の探索が終わった時点で black になり、db から着いても循環にしない。本当の循環（db → cache → db）は、cache の探索中に gray の db に戻るので検出される。

```
== 修正版（三色）
  ひし形（http・db → log）     循環なし
  本当の循環（db→cache→db）     循環あり: app -> db -> cache -> db
```

### 再発防止

- 循環の検出のテストに、ひし形（合流）と自己ループと本当の循環の 3 種類を必ず入れる（Build の `topo_sort_detects_cycle_but_not_diamond`）。
- 小さな一直線の例だけでは、この誤りは見えない。
- 再帰で書いているので、依存の深いプロジェクトでは §Principles の再帰の深さの問題も起きうる。Go の goroutine のスタックは伸びるが、他の言語に移植するときは明示的なスタックにする。

---

## 4. Step 8: 実務の設計を読む（Russ Cox「Minimal Version Selection」）

Russ Cox「Minimal Version Selection」（Go & Versioning, Part 4、2018-02-21）https://research.swtch.com/vgo-mvs

- ビルドに使うモジュールの一覧（build list）の作り方: 「start the list with the target itself, and then append each requirement's own build list. If a module appears in the list multiple times, keep only the newest version.」
- グラフの探索としての言い換え: 「The rough build list for M is also just the list of all modules reachable in the requirement graph starting at M and following arrows.」「This can be computed by a trivial recursive traversal of the graph, taking care not to visit a node that has already been visited.」
- 計算量: 素朴な再帰の定義は「potentially requiring time exponential in the size of an acyclic module requirement graph and running forever on a cyclic graph.」訪問済みを管理する探索は、各モジュールを 1 回だけ訪れるので、build list の大きさと辿る辺の数に比例する。
- 循環: 「Our algorithms must not assume the module requirement graph is acyclic.」モジュールの機能を別のモジュールに移すときに、互いに依存する循環が必要になることがある。
- 他のパッケージマネージャとの違い: 一般的な版の選択は SAT（充足可能性問題）になりうる。「To avoid NP-completeness, we need to limit the version selection problem to stay within one of Schaefer's restricted classes.」MVS は「the intersection of three of the six tractable SAT subproblems: 2-SAT, Horn-SAT, and Dual-Horn-SAT」に入る。

**01-6 との対応**:
- MVS の中心は「到達可能な頂点をすべて訪れる」探索で、01-6 の BFS・DFS と同じ O(V + E)。§2 の `mvs.go` はこれを 10 並列で行っている。
- 「訪問済みを管理しないと、循環のあるグラフで止まらない」は、Investigate の誤りとは逆向きの失敗（循環を見逃して無限ループ）。訪問済みの管理は、止まるためと、合流を循環と誤らないための両方で必要。
- 問題の定義を工夫して（「最新」ではなく「要求された中の最小」を選ぶ）、NP 完全な問題をグラフの探索で解ける問題に変えた。データ構造とアルゴリズムの選択以前に、問題の形を変える設計の例。

確認した資料: https://research.swtch.com/vgo-mvs（2026-12-17）。
