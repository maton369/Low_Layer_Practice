# 01 data_structures_and_memory

基本的なデータ構造が、メモリ上でどう表され、各操作に何回のメモリアクセス・割り当て・コピーがかかるかを理解する。標準ライブラリ（Go の slice・map、Rust の Vec・HashMap）の実装を読み、AI が書いたコードのデータ構造の選択と計算量を評価できるようにする。
対応表と根拠は `docs/CURRICULUM.md` の 01 の節。前提はモジュール 00（特に 00-4 のキャッシュと局所性）。

## 進め方

予測・実装・調査はエージェントが実演し、理解度確認は行わない（`AGENTS.md` §2）。各トピックは `<トピック>_principles.md`（原理・予測）、`<トピック>_walkthrough.md`（演習の解説）、`DESIGN.md`、`RESULTS.md`、`KEY_POINTS.md` に記録する。

## トピック

| # | トピック | 主な参照 | 状態 |
|---|---|---|---|
| 01-1 | 計算量と動的配列（償却解析、Go の slice、Rust の Vec） | MIT 6.006 L2（Data Structures and Dynamic Arrays）、CS:APP 9.9 | 完了（2026-12-17） |
| 01-2 | 連結リスト・スタック・キュー・リングバッファ | MIT 6.006 L2 | 完了（2026-12-17） |
| 01-3 | ハッシュテーブル（開番地法、Go の Swiss Table map） | MIT 6.006 L4 | 完了（2026-12-17） |
| 01-4 | ヒープ・ソート・二分探索 | MIT 6.006 L3・L5・L8 | 完了（2026-12-17） |
| 01-5 | 木（平衡二分探索木・B-tree・トライ）とスキップリスト | MIT 6.006 L6〜7（B-tree・トライ・スキップリストは 6.006 の範囲外） | 完了（2026-12-17） |
| 01-6 | グラフ探索（BFS・DFS・Dijkstra） | MIT 6.006 L9〜13 | 完了（2026-12-17） |
| 01-7 | メモリアロケーション（free list・アリーナ）と所有権（Rust）・RAII | CS:APP 9.9、OSTEP 17 | 完了（2026-12-17） |

トピックの分け方はエージェントの案（2026-12-17）。MIT 6.006 の講義番号は OCW Spring 2020 の Lecture Videos の番号（一覧は `docs/SOURCES.md`）。講義の課題は Python なので、演習は独自に設計する。

## 01-1 計算量と動的配列

### 学習目的

「末尾への追加は O(1)」がなぜ成り立つのか（償却解析）、伸ばし方を誤ると O(n²) になること、容量を伸ばしたときに古いポインタ・スライスが何を指すのかを説明できるようにする。Go の slice の共有による不具合を、len・cap・底の配列から調べられるようにする。

### 対応する教材

- MIT 6.006 Spring 2020 Lecture 2（Data Structures and Dynamic Arrays）
- CS:APP 3rd ed. 9.9（動的メモリ割り当て。realloc の前提）

### 実務での例

- Go で `make([]T, 0, n)` によって割り当て回数を減らす（ベンチマークで 19 回 → 1 回）
- Go の slice を関数に渡して append したら、呼び出し元のデータが書き換わった（底の配列の共有）
- C/C++ で vector の要素へのポインタ・イテレータを保持したまま追加して、解放済みの領域を読む

### 演習方式（エージェントが実演）

- Build: C の動的配列（あふれの検査、realloc の失敗時に元を保つ）（`exercises/01-1-vec/`）
- Read: Go の `runtime.nextslicecap`、Rust の `RawVec::grow_amortized`
- Investigate: 木の全経路を集める Go のコードが、深さによって壊れる（`experiments/01-1/go/alias/`）

原理と予測は `01-1_principles.md`、解説は `01-1_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Go の slice の伸ばし方の変更（CL 347917、Go 1.18）。解説は `01-1_walkthrough.md` §4。

| 場面 | 01-1 の知識 |
|---|---|
| 要素数が分かっている slice・Vec | 先に容量を確保する（`make(..., 0, n)`、`Vec::with_capacity`） |
| 受け取った slice に append する関数 | 呼び出し元と底の配列を共有しうる。返り値を使う、保存するなら `slices.Clone` |
| 再帰・ループで使い回す slice を保存する | 保存するときに複製する（Investigate） |
| 要素へのポインタを保持したまま追加する | 移動で無効になる。添字で持つか、追加を終えてからポインタを取る |
| 独自のバッファの伸ばし方 | 一定量ずつ伸ばすと O(n²)。倍率で伸ばす |

## 01-2 連結リスト・スタック・キュー・リングバッファ

### 学習目的

連結リストと配列の違いを、計算量だけでなくメモリの並びとキャッシュから説明できるようにする。キューを配列で作るときの選択（詰める・ずらす・環状に使う）と、それぞれの計算量・メモリ保持の問題を判断できるようにする。

### 対応する教材

- MIT 6.006 Spring 2020 Lecture 2（Data Structures and Dynamic Arrays。連結リストとシーケンスの操作）

### 実務での例

- Go の buffered channel は内部がリングバッファ（`runtime/chan.go` の `hchan`）
- ジョブキュー・バッチ処理で、処理済みの要素がメモリに残り続ける（slice の先頭からの取り出し）
- Linux カーネルの intrusive list（`list_head`）、LRU キャッシュ（連結リスト + ハッシュ表。01-3 で使う）

### 演習方式（エージェントが実演）

- Build: 固定長のリングバッファ（Rust、`exercises/01-2-ring/`、`VecDeque` と照合）
- Read: Go の `hchan`（channel のリングバッファ）、Rust の `VecDeque`
- Investigate: ジョブキューの長さは数件なのに、メモリが解放されない（`experiments/01-2/go/retention/`）

原理と予測は `01-2_principles.md`、解説は `01-2_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Go 1.22 の `slices.Delete` などが末尾をゼロにする変更（Issue #63393）。解説は `01-2_walkthrough.md` §4。

| 場面 | 01-2 の知識 |
|---|---|
| Go で slice をキューに使う | 取り出した位置を nil にするか、リングバッファ・channel を使う |
| 要素を削除した slice に大きなオブジェクトへのポインタがある | 末尾の残りをゼロにする（Go 1.22 以降の `slices.Delete` は自動） |
| 連結リストを使うか迷う | 走査が多いなら配列。位置が分かっている所への挿入・削除が多く、要素を動かしたくないときだけ連結リスト |
| 上限のあるキュー | 満杯時の動作（待つ・捨てる・拒否）を決める |

## 01-3 ハッシュテーブル

### 学習目的

ハッシュ表の平均 O(1) が、使用率・ハッシュ関数・衝突の扱いという条件の上に成り立っていることを説明し、条件が崩れたとき（偏ったキー、攻撃、削除の多用）に何が起きるかを判断できるようにする。Go の map（Swiss Table）の設計を読めるようにする。

### 対応する教材

- MIT 6.006 Spring 2020 Lecture 4（Hashing）

### 実務での例

- HashDoS（衝突するキーを大量に送る攻撃）と、乱数の鍵を持つハッシュによる対策
- 構造を持つ ID（シャード番号や時刻を下位・上位ビットに持つ ID）と自作のハッシュ表・シャーディングの偏り
- Go の map の反復順序に依存したコード、テストの不安定さ

### 演習方式（エージェントが実演）

- Build: 開番地法（線形探索）のハッシュ表（Rust、`exercises/01-3-hashmap/`、std の `HashMap` と照合）
- Read: Go の `internal/runtime/maps`（Swiss Table、制御バイトの同時比較）
- Investigate: ある取引先のデータだけ集計が数百倍遅い（`experiments/01-3/go/hashdos/`）

Rust の `HashMap` の実装（hashbrown）は標準ライブラリのソース（rust-src）に含まれず、今回は読んでいない。

原理と予測は `01-3_principles.md`、解説は `01-3_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Go 1.24 の Swiss Table の map（Go ブログ、リリースノート）。解説は `01-3_walkthrough.md` §4。

| 場面 | 01-3 の知識 |
|---|---|
| 外部から来るキーでハッシュ表を作る | 乱数の鍵を持つハッシュ（Go の map、Rust の既定）。速いハッシュに替えるのは、キーが信頼できるときだけ |
| 自作のハッシュ表・シャーディング | 下位ビットが偏るキー（2 のべき乗の刻み）で試す。混ぜる関数を通す |
| map の反復順序 | Go では毎回変わる。順序が必要ならキーをソートする |
| 少数の固定のキー | 8 個以下なら slice の線形探索でもよい |
| 平均は速いのに一部のリクエストが遅い | 探索長の最大値（テール）を見る |

## 01-4 ヒープ・ソート・二分探索

### 学習目的

優先度付きキュー（ヒープ）、ソート、二分探索の計算量と、それが成り立つ前提（入力の並び、比較関数の一貫性、整数の幅）を説明できるようにする。標準ライブラリのソートが教科書のアルゴリズムをどう組み合わせているかを読めるようにする。

### 対応する教材

- MIT 6.006 Spring 2020 Lecture 3（Sets and Sorting）、Lecture 5（Linear Sorting）、Lecture 8（Binary Heaps）

### 実務での例

- タイマー・スケジューラ・上位 k 件（ヒープ。Go の runtime のタイマー）
- ランキングや一覧の並べ替えで、NaN や不整合な比較関数のために順序が崩れる
- 二分探索の境界・中央の計算の誤り

### 演習方式（エージェントが実演）

- Build: 二分ヒープ・ヒープソート・二分探索（Rust、`exercises/01-4-heap/`、比較回数で O(n) の構築を確認）
- Read: Go の `pdqsortOrdered`、runtime のタイマーのヒープ、Rust の `sort_by` の契約
- Investigate: ある日のランキングだけ順序が崩れる（`experiments/01-4/go/nansort/`）

原理と予測は `01-4_principles.md`、解説は `01-4_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Joshua Bloch「Nearly All Binary Searches and Mergesorts are Broken」（2006）。解説は `01-4_walkthrough.md` §4。

| 場面 | 01-4 の知識 |
|---|---|
| 浮動小数点のキーで並べる | `cmp.Compare`・`total_cmp` を使う。NaN を事前に除く |
| 比較関数を自分で書く | 推移律を満たすか。複数のキーは `cmp.Or` などで順に比べる |
| 上位 k 件・期限の近い順 | ヒープ。全体をソートするより O(n log k) で済む |
| 大きなソート済み配列の検索 | 二分探索は 1 回数百 ns になりうる。検索が多いならハッシュ表か B-tree |
| 自前の二分探索 | 不変条件で書く。中央は `lo + (hi - lo) / 2`。標準の関数（`slices.BinarySearch`・`partition_point`）を優先する |

## 01-5 木（平衡二分探索木・B-tree・トライ）とスキップリスト

### 学習目的

二分探索木が挿入の順序で崩れること、平衡化（回転）でそれを防ぐこと、同じ O(log n) でも B-tree が二分木より速い理由を、メモリの読み方から説明できるようにする。順序付きの構造（木・スキップリスト）とハッシュ表の使い分けを判断できるようにする。

### 対応する教材

- MIT 6.006 Spring 2020 Lecture 6（Binary Trees, Part 1）、Lecture 7（Binary Trees, Part 2: AVL）
- B-tree・トライ・スキップリストは 6.006 の範囲外。B-tree は Rust の `BTreeMap` の doc コメントとソース、05 で CMU 15-445 の B+Tree を扱う

### 実務での例

- 連番・時系列の ID を、平衡化しない木や偏るシャーディングに入れて性能が崩れる
- 範囲検索のある索引（DB の B+Tree、メモリ上の順序付きマップ）
- Redis のソート済み集合（スキップリスト）、HTTP のルーター（radix tree）

### 演習方式（エージェントが実演）

- Build: AVL 木の順序付きマップ（Rust、`exercises/01-5-avl/`、`BTreeMap` と照合・計測）
- Read: Rust の `BTreeMap`（doc コメントの設計の理由、ノードの形、ノードの中の線形探索）
- Investigate: 本番だけ、データが増えるほど注文の索引が遅くなる（`experiments/01-5/go/bst/`）
- トライとスキップリストは原理のみ（理由は `01-5_principles.md` の冒頭）

原理と予測は `01-5_principles.md`、解説は `01-5_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Redis の作者 antirez による、スキップリストを選んだ理由（Hacker News、2010）。解説は `01-5_walkthrough.md` §4。

| 場面 | 01-5 の知識 |
|---|---|
| 順序付きのマップが要る | Rust は `BTreeMap`。Go は標準にないので、ソート済み slice か定番の B-tree の実装 |
| 自作の木 | 平衡化しないものを本番に置かない。連番・ソート済みの入力で試す |
| 範囲検索・前方一致 | 順序付きの木・トライ。ハッシュ表は全件を調べることになる |
| 検索だけ | ハッシュ表が最速（100 万件で 35〜49 ns） |

## 01-6 グラフ探索（BFS・DFS・Dijkstra）

### 学習目的

グラフの表現と基本の探索（BFS・DFS・トポロジカルソート・Dijkstra）を、依存関係の解決・循環の検出・経路の計算という実務の問題に当てはめて説明できるようにする。循環の検出の誤りと、再帰の深さによる異常終了を、原因から調べられるようにする。

### 対応する教材

- MIT 6.006 Spring 2020 Lecture 9（Breadth-First Search）、10（Depth-First Search）、11（Weighted Shortest Paths）、12（Bellman-Ford）、13（Dijkstra）

### 実務での例

- パッケージ・ビルド・マイグレーションの依存の順序と循環の検出（Go の import cycle、Go modules）
- デッドロックの検出（待ちグラフの循環。03 で扱う）
- 障害の影響範囲（依存グラフでの到達範囲）、ルーティング（Dijkstra）

### 演習方式（エージェントが実演）

- Build: CSR のグラフと BFS・トポロジカルソート・Dijkstra（Rust、`exercises/01-6-graph/`、Bellman-Ford と照合）
- Read: Go の `cmd/go/internal/mvs`（モジュールの依存グラフの探索）と `load.reusePackage`（import の循環の検出）
- Investigate: 循環依存はないのに「循環依存がある」と報告される（`experiments/01-6/go/deps/`）

原理と予測は `01-6_principles.md`、解説は `01-6_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Russ Cox「Minimal Version Selection」（2018）。解説は `01-6_walkthrough.md` §4。

| 場面 | 01-6 の知識 |
|---|---|
| 依存の順序を決める | トポロジカルソート（Kahn）。並べられない頂点が残れば循環 |
| 循環を検出してエラーを出す | 三色の DFS。経路（探索中の頂点の列）をエラーに含める |
| 深いグラフ・木を再帰でたどる | 入力で深さが決まるなら明示的なスタックにする |
| 重み付きの最短経路 | Dijkstra（非負の重み）。負の重みがあるなら Bellman-Ford |
| ベンチマークで構造を比べる | 両方が同じデータを読み書きしているかを先に確かめる |

## 01-7 メモリアロケーション（free list・アリーナ）と所有権・RAII

### 学習目的

malloc がメモリをどう切り分け、いつ OS に返すかを説明し、「解放したのにメモリが減らない」問題を断片化と寿命の観点から調べられるようにする。用途を絞った割り当て（プール・アリーナ）と、言語ごとの所有権の仕組み（C の規約、C++ の RAII、Rust の借用検査、Go の GC）の違いを説明できるようにする。

### 対応する教材

- CS:APP 3rd ed. 9.9（Dynamic Memory Allocation）。malloc lab の課題は使わず、プールとアリーナの独自演習にした
- OSTEP 17（Free-Space Management）

### 実務での例

- 長く動くサーバーで RSS が下がらない（glibc の断片化、`malloc_trim`、jemalloc への差し替え）
- リクエスト・バッチ単位のアリーナ（protobuf の Arena、コンパイラ）
- Go の GC の負荷と、Go のアリーナの提案（保留中）

### 演習方式（エージェントが実演）

- Build: 固定長オブジェクトのプールとアリーナ（C、`exercises/01-7-pool/`、ASan の毒で解放後の使用を検出）
- Read: Go の `runtime/malloc.go` の設計と、大きさの区分の表（01-1 の 6784 バイトを確認）
- Investigate: バッチの大半を解放したのに RSS が下がらない（`experiments/01-7/c/fragment.c`）

原理と予測は `01-7_principles.md`、解説は `01-7_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Go のアリーナの提案（Issue #51317、無期限の保留）。解説は `01-7_walkthrough.md` §4。

| 場面 | 01-7 の知識 |
|---|---|
| 解放したのに RSS が下がらない | 断片化を疑う。アロケータの統計で「使用中」と「確保済みの空き」を分ける |
| リクエスト・バッチ単位の一時データ | アリーナにまとめる。残すものは別の場所に移す |
| 同じ大きさのオブジェクトを大量に作って捨てる | プール（Go なら `sync.Pool`） |
| 自作のアロケータのテスト | ASan の毒を付けて、解放後の使用を検出できるようにする |
| Go のメモリの使用量 | `runtime.MemStats` と GC の設定。GC は到達できるものを回収しない（01-2） |

## モジュール 01 のまとめ

7 つのトピックを終えた（2026-12-17）。データ構造の計算量は、メモリの並び（連続か、ポインタをたどるか）と、前提（入力の分布、比較関数の一貫性、整数の幅、寿命）が崩れたときに大きく変わる。各トピックの Investigate は、どれも「小さな入力・ランダムな入力のテストでは見えず、本番の分布で表れる」不具合だった。

