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
| 01-3 | ハッシュテーブル（開番地法、Go の Swiss Table map、Rust の hashbrown） | MIT 6.006 L4 | 未着手 |
| 01-4 | ヒープ・ソート・二分探索 | MIT 6.006 L3・L5・L8 | 未着手 |
| 01-5 | 木（平衡二分探索木・B-tree・トライ）とスキップリスト | MIT 6.006 L6〜7（B-tree・トライ・スキップリストは 6.006 の範囲外） | 未着手 |
| 01-6 | グラフ探索（BFS・DFS・Dijkstra） | MIT 6.006 L9〜13 | 未着手 |
| 01-7 | メモリアロケーション（free list・アリーナ）と所有権（Rust）・RAII | CS:APP 9.9、OSTEP 17 | 未着手 |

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

