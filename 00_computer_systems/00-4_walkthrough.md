# 00-4 解説: 行列積のアクセス順序、Go runtime のパディング、偽共有の調査

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 00-4、数値は `RESULTS.md` の 00-4。

---

## 1. Build: `exercises/00-4-matmul/src/lib.rs`

### ijk と ikj の違いは、内側のループが読むアドレスの並び

c = a × b（すべて n×n、行優先）。要素 (i, j) は `data[i * n + j]`。

```
ijk の内側（p が動く）:  a[i][p] → a の 1 行を順に読む（連続）
                         b[p][j] → b の 1 列を読む（n*8 バイトおき）  ← 1 ラインで 1 要素しか使わない
ikj の内側（j が動く）:  b[p][j] → b の 1 行を順に読む（連続）
                         c[i][j] → c の 1 行を順に読み書きする（連続）
```

n = 1024 で、b の 1 列を読むと 1024 本の別々のラインに触れる。ikj では同じ 1024 要素が 1024×8 / 128 = 64 本のラインに収まる（ラインを 128 バイトとした場合）。

### ベクトル化も変わる

| | 内側のループの形 | 機械語 |
|---|---|---|
| ijk | `s += a[i][p] * b[p][j]`（1 つの合計に順に足す） | スカラーの `fmul`・`fadd` |
| ikj | `c[i][j] += a_ip * b[p][j]`（要素ごとに独立） | ベクトルの `fmul`・`fadd`（f64 を 2 つずつ） |

ijk の合計を 2 つずつ並行して足すと、足す順序が変わり、00-2 の非結合性で結果が変わりうる。コンパイラは結果を変える最適化をしないので、ベクトル化しない。ikj は c の各要素が独立なので、順序を変えずに 2 要素を同時に計算できる。
ikj が速い理由（n = 1024 で約 40 倍、n = 256 で 6 倍）は、キャッシュとベクトル化の両方で、この実験ではどちらがどれだけ効いたかを分けていない。

### ブロック化が効かなかった

CS:APP 6.6 や多くの教科書では、行列がキャッシュに入らない大きさでブロック化が効くと説明する。この環境では、n = 2048（1 行列 32 MiB）でも ikj が最速で、ブロックが小さいほど遅かった。

観測から言えること:
- ikj の内側は b と c の行を連続して読む。プリフェッチャが待ち時間を隠し、読み込みが計算に追いついている可能性がある（ikj の速度は n = 256 から 2048 までほぼ一定の 6.7〜7.9 GFLOP/s）。
- ブロックが小さいと、内側のループが短くなる（16 要素 = ベクトル 8 回）。ループの準備と後始末の割合が増え、b の行を 16 要素ずつ別のページから読むことになる。

ただし、これらは推測で、キャッシュミスや TLB ミスの回数は測っていない（Docker の VM にハードウェアカウンタがない）。ネイティブ Linux なら `perf stat -e cache-misses,dTLB-load-misses` で確かめられる。

**ここから言えること**: 「ブロック化は速い」は条件付きの主張。最適化を入れる前と後で計測し、効かなければ入れない。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | `matmul_blocked` はブロックの大きさを呼び出し側に任せている。実務なら、計測で選んだ既定値を持つか、BLAS を使う |
| 任意 | ijk の合計を複数の変数に分けて足すとベクトル化できるが、足す順序が変わりテストの前提（完全一致）が崩れる。許容誤差のテストに変える必要がある |
| 問題なし | 内側の次元の検査、ブロックの端（`min(k)`）、`Vec<f64>` 1 本の表現、足す順序の一致 |

---

## 2. Read: Go runtime のパディング（Go 1.27.5）

### `internal/cpu`

```go
// src/internal/cpu/cpu_arm64.go
// CacheLinePadSize is used to prevent false sharing of cache lines.
// We choose 128 because Apple Silicon, a.k.a. M1, has 128-byte cache line size.
// It doesn't cost much and is much more future-proof.
const CacheLinePadSize = 128
```

amd64 は 64（`cpu_x86.go`）。`cpu.go` には「There is currently no runtime detection of the real cache line size」とあり、実行時にはラインの大きさを調べず、アーキテクチャごとの定数を使う。

### runtime での使われ方

| ファイル | 対象 | 書き方 |
|---|---|---|
| `runtime/mheap.go:208〜213` | `mcentral`（大きさの種類ごとの空き領域の管理）の配列 | 「spaced CacheLinePadSize bytes apart, so that each mcentral.lock gets its own cache line」。`pad [(CacheLinePadSize - Sizeof(mcentral{}) % CacheLinePadSize) % CacheLinePadSize]byte` |
| `runtime/sema.go:53` | `semaRoot`（sync.Mutex などの待ち行列）の表 | `pad [CacheLinePadSize - Sizeof(semaRoot{})]byte` |
| `runtime/stack.go:155` | スタックのプール | mheap と同じ形 |

`mheap.go` の式は「要素の大きさを CacheLinePadSize の倍数に切り上げる」計算。最後の `% CacheLinePadSize` は、要素がちょうど倍数のときに 128 バイトを足さないため。

なぜ必要か: `mcentral` はメモリ割り当てのたびに、別々の P（Go の論理プロセッサ）からロックされる。大きさの種類が違う `mcentral` どうしは無関係だが、隣り合って同じラインにあると、片方のロック操作でもう片方のラインも無効になる。Investigate で観測した偽共有と同じ問題を、runtime はこの形で避けている。

---

## 3. Investigate: goroutine を増やすと、1 つずつのカウンタの更新が遅くなる

`experiments/00-4/go/falseshare/`。

### 症状

各 goroutine は自分専用のカウンタ `counters[w]` だけを `atomic.Add` で増やす。共有する変数もロックもない。それでも、2000 万回の更新が 1 goroutine では 72 ms、8 goroutine（それぞれ 2000 万回）では約 5000 ms かかった。並列に動くなら 72 ms 前後のはず。

### 仮説と検証

1. **CPU が足りない**: GOMAXPROCS = 10、goroutine は最大 8。違う。
2. **atomic 命令そのものが遅い**: 1 goroutine では 1 回 3.6 ns。違う。
3. **カウンタが同じキャッシュラインにある（偽共有）**: `atomic.Int64` は 8 バイトなので、8 つのカウンタは 64 バイトに収まる。要素の間隔だけを 64・128 バイトに変えた。→ 8 並列で 5000 ms → 130 ms（64）→ 65 ms（128）。間隔だけで 77 倍変わった。

### 原因

あるコアがラインに書き込むと、そのラインを持つ他のコアのコピーは無効になり、次に書くコアはラインを取り直す（§5 の coherence）。変数が別々でも、ラインが同じならこれが毎回起きる。

### ラインは 64 か 128 か

| 観測 | 64 バイト説 | 128 バイト説 |
|---|---|---|
| stride の曲がり角が 128 | 隣のラインも一緒に運ぶプリフェッチャがあれば説明できる | そのまま説明できる |
| 同じ 128 バイト区画の 0 と 64 の 2 つでは遅くならない | そのまま説明できる | 説明できない |
| 64 間隔の 4・8 並列が 128 間隔より遅い | 説明できない | 説明できる |

どちらの説でも説明できない観測が残った。Go の runtime が「M1 は 128」としていること、crossbeam が Intel について「64 バイトのラインを 2 本ずつ運ぶ」と書いていること（§4）は、どちらも 128 バイトのパディングを選ぶ理由になる。ハードウェアカウンタのない VM の計測だけでは、ラインの大きさは決められなかった。

### 修正と再発防止

- 修正: 書き込む変数どうしの間隔を 128 バイトにする（Go なら `_ [128 - 8]byte` を足す。`golang.org/x/sys/cpu.CacheLinePad` も使える）。8 並列で 65 ms になり、1 goroutine と同じになった。
- より良い設計: 各 goroutine はローカル変数で数え、最後に 1 回だけ合計する。共有するラインがなくなる。
- 再発防止: 並列化したのに速くならないときは、goroutine 数を 1・2・4・8 と変えて時間を測る。並列数とともに 1 件あたりの時間が増えるなら、共有している何か（ロック・atomic・ライン）を疑う。

---

## 4. Step 8: 実務のコードを読む（crossbeam の `CachePadded`）

https://github.com/crossbeam-rs/crossbeam/blob/master/crossbeam-utils/src/cache_padded.rs（2026-12-17 に読んだ master。コミットは記録していない）

Rust の並行処理ライブラリ crossbeam の `CachePadded<T>` は、値をラインの大きさにそろえて詰める型。

- 目的（doc comment）: 「Updating an atomic value invalidates the whole cache line it belongs to, which makes the next access to the same cache line slower for other CPU cores.」例として、並行キューの head と tail を別のラインに置く。
- 大きさ: x86-64・aarch64・powerpc64 は 128、arm・mips などは 32、s390x は 256、その他は 64。
- 128 の理由:
  - x86-64: 「Starting from Intel's Sandy Bridge, spatial prefetcher is now pulling pairs of 64-byte cache lines at a time, so we have to align to 128 bytes rather than 64.」（Intel の最適化マニュアルと Facebook folly を引用）
  - aarch64: 「big.LITTLE architecture has asymmetric cores and "big" cores have 128-byte cache line size.」
- 「N is just a reasonable guess and is not guaranteed to match the actual cache line length」とも書いている。

ここから言えること:
- 実務のライブラリも、実行時にラインの大きさを調べず、アーキテクチャごとの推定値を使っている。小さすぎると偽共有が残り、大きすぎてもメモリが少し増えるだけなので、大きめを選ぶ。
- x86-64 でラインは 64 バイトなのに 128 にそろえる理由は「隣のラインも運ぶプリフェッチャ」。今回の観測（衝突は 64 単位、stride の曲がり角は 128）と同じ形の説明で、ラインの大きさと「そろえるべき間隔」は別のもの。
