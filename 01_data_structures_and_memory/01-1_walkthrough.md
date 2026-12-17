# 01-1 解説: C の動的配列、Go と Rust の伸ばし方、slice の共有による不具合

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 01-1、数値は `RESULTS.md` の 01-1。

---

## 1. Build: `exercises/01-1-vec/vec.c`

### vec_reserve の流れ

```c
if (additional > SIZE_MAX - v->len) return -1;      // ① len + additional のあふれ
size_t need = v->len + additional;
if (need <= v->cap) return 0;                        // ② 足りていれば何もしない
size_t ncap = v->cap <= SIZE_MAX / 2 ? v->cap * 2 : need;   // ③ 2 倍（2 倍があふれるなら need）
if (ncap < need) ncap = need;
if (ncap < MIN_CAP) ncap = MIN_CAP;
if (ncap > (size_t)PTRDIFF_MAX / sizeof *v->data) return -1; // ④ バイト数のあふれと上限
int64_t *p = realloc(v->data, ncap * sizeof *p);
if (p == NULL) return -1;                            // ⑤ 失敗しても v は元のまま
```

- ① と ④ は 00-1 の「符号なしは折り返す」への対策。検査せずに `ncap * 8` を計算すると、巨大な値が小さな値に折り返し、小さな領域を確保して、その外に書き込む。メモリ安全性の脆弱性の典型（09 で再度扱う）。
- ④ の `PTRDIFF_MAX`: C ではポインタの差が `ptrdiff_t`（符号付き）で表せる大きさまでしかオブジェクトを作れない。Rust の `finish_grow` も `isize::MAX` を上限にしている（下の Read）。
- ⑤ `realloc` は失敗すると NULL を返し、元の領域は解放しない。`v->data = realloc(v->data, …)` と直接書くと、失敗したときに元の領域へのポインタを失う（メモリリーク）。

### 伸ばし方の実験で予想と違ったこと

一定量（4096 要素）ずつ伸ばすと、自分で malloc + memcpy する版はコピー量 244 倍・271 ms と、理論どおり遅かった。ところが realloc に任せた版は 1.1 ms で、2 倍で伸ばす版と変わらなかった。

strace では `mremap`（ページの付け替え）は 0 回で、`brk`（ヒープの末尾を伸ばす）が約 30 回だった。領域がヒープの末尾にあって、その場で伸ばせたと考えられる。この配置になる理由（glibc の mmap のしきい値が動的に上がる仕組み）は推測で、glibc のソースは読んでいない。

ここから言えること: 「一定量ずつ伸ばすと遅い」はコピーが起きる場合の話で、アロケータと領域の配置で結果が変わる。ただし、他の割り当てが間に入ればその場で伸ばせなくなる。realloc の幸運な配置に頼らず、倍率で伸ばす。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | 縮める操作（`shrink_to_fit`）がない。一度大きくなると、要素を減らしてもメモリは戻らない |
| 任意 | 要素の型が int64_t に固定。実務ではマクロか `void *` と要素の大きさで汎用にする |
| 問題なし | 3 種類のあふれの検査、realloc の失敗時に元を保つ、`vec_free` の後に初期状態に戻す（2 回呼んでも安全） |

---

## 2. Read: Go と Rust の伸ばし方

### Go: `runtime.nextslicecap`（`src/runtime/slice.go`、Go 1.27.5）

```go
newcap := oldCap
doublecap := newcap + newcap
if newLen > doublecap { return newLen }   // 一度に大量に追加するときは、必要な数ちょうど
const threshold = 256
if oldCap < threshold { return doublecap } // 小さいうちは 2 倍
for {
    newcap += (newcap + 3*threshold) >> 2  // 2 倍から 1.25 倍へ滑らかに移る
    if uint(newcap) >= uint(newLen) { break }  // 足りたか（あふれも同時に検査）
}
```

- `newcap += (newcap + 768) / 4` は、倍率 = 1.25 + 192/newcap。newcap = 256 で 2.0、大きくなるほど 1.25 に近づく。
- 続く `growslice` は `roundupsize`（割り当ての大きさの区分への切り上げ）を呼ぶ。そのため実際の cap は式より大きい（512 → 式では 832、実際は 848）。
- あふれの検査を `uint` の比較 1 回でまとめている。newLen > 0 なので、newcap が負に折り返すと、uint では非常に大きな値になり、ループを抜ける。その後 `newcap <= 0` なら newLen を返す。00-1 の、符号付きと符号なしの読み替えを使った書き方。

### Rust: `RawVecInner::grow_amortized`（`alloc/src/raw_vec/mod.rs`、Rust 1.100.1）

```rust
let required_cap = len.checked_add(additional).ok_or(CapacityOverflow)?;
// This guarantees exponential growth. The doubling cannot overflow
// because `cap <= isize::MAX` and the type of `cap` is `usize`.
let cap = cmp::max(self.cap.as_inner() * 2, required_cap);
let cap = cmp::max(min_non_zero_cap(elem_layout.size()), cap);
```

- 常に 2 倍（観測と一致）。最小容量は要素の大きさで変わる（`min_non_zero_cap`: 1 バイトなら 8、1024 バイト以下なら 4、それより大きければ 1）。小さい要素で 1 → 2 → 4 と細かく再確保しないため。
- 2 倍があふれない理由をコメントで説明している: cap は `isize::MAX` 以下なので、usize で 2 倍しても収まる。C の vec では、この不変条件がないので ③ で検査した。
- `checked_add` で len + additional のあふれを検査する（C の ①）。

| | Go | Rust | 01-1 の C |
|---|---|---|---|
| 倍率 | 2 倍 → 1.25 倍に近づく | 2 倍 | 2 倍 |
| 最小 | 型による（観測: int64 で 4、24 バイトで 1） | 1 バイトで 8、1024 バイト以下で 4 | 4 |
| 大きさの区分への切り上げ | する（`roundupsize`） | しない（アロケータに任せる） | しない |
| 失敗 | panic（`growslice` の検査。メッセージは確かめていない） | 既定は abort、`try_reserve` で Result | -1 を返す |

---

## 3. Investigate: 木の全経路を集める Go のコードが、深さによって壊れる

`experiments/01-1/go/alias/`。

### 症状

完全二分木の根から各葉までの経路を集める `allPaths`。深さ 1〜3 では正しく、深さ 4 では経路が重複した。深さ 5 では正しく、6〜8 では壊れた。木が大きいほど壊れるわけではない。

### 観測

深さ 4 の出力に、各経路の len・cap・先頭のアドレスを足した。

```
[1 2 4 9] (len=4 cap=4 &p[0]=0x…60a0)   ← 本来は [1 2 4 8]
[1 2 4 9] (len=4 cap=4 &p[0]=0x…60a0)
[1 2 5 11] (len=4 cap=4 &p[0]=0x…60c0)  ← 本来は [1 2 5 10]
[1 2 5 11] …
```

隣り合う 2 つの経路（同じ親を持つ左右の葉）が、同じアドレスの配列を指している。

### 原因

```go
path = append(path, n.val)       // 親の path に自分を追加
if 葉 { res = append(res, path) } // path（の底の配列）をそのまま保存
walk(n.left, path)
walk(n.right, path)              // 左と同じ path を渡す
```

深さ 4 の木で、葉の親の時点の path は len = 3。cap は 1 → 2 → 4 と伸びたので 4 で、1 つ余っている。

1. 左の葉: `append` は cap に余りがあるので、**同じ底の配列** の 4 番目に 8 を書き、それを res に保存する
2. 右の葉: 同じ親の path（len = 3、cap = 4）に append する。同じ 4 番目を 9 で上書きする
3. 保存済みの左の経路も、同じ底の配列なので `[1 2 4 9]` になる

深さ 5 では、葉の親の時点で len = 4、cap = 4（余りなし）。葉の append は新しい配列を作るので、左右の葉は別々の配列になり、偶然正しく動く。正しく動くのは、深さ − 1 が 2 のべき乗（cap に余りがない）のときだけ。

### 修正と再発防止

- 修正: 保存するときに複製する（`res = append(res, slices.Clone(path))`）。全深さで正しくなった。
- 再発防止:
  - 「再帰やループで使い回す slice を、どこかに保存する」箇所では必ず複製する（バックトラッキング、バッファの再利用）。
  - テストでは、大きさを 1 つだけ試さない。cap の境界（2 のべき乗の前後）を含む複数の大きさで試す。今回は深さ 5 だけを試していたら見つからなかった。
  - Go の `-race` はこの不具合を検出しない（goroutine を使っていない）。

---

## 4. Step 8: 実務の変更を読む（Go の slice の伸ばし方、CL 347917）

- コミット 2dda92ff6f9f07eeb110ecbf0fc2d7a0ddd27f9d「runtime: make slice growth formula a bit smoother」（Keith Randall、2021-09-27、レビュー https://go-review.googlesource.com/c/go/+/347917）
- 変更前: 1024 要素未満は 2 倍、1024 以上は 1.25 倍。境目で倍率が急に変わる。
- 変更後: 256 要素から倍率を少しずつ下げる。コミットメッセージの表:

| 元の cap | 倍率 |
|---|---|
| 256 | 2.0 |
| 512 | 1.63 |
| 1024 | 1.44 |
| 2048 | 1.35 |
| 4096 | 1.30 |

- コミットメッセージの説明:
  - 「the real growth factor, both before and now, is somewhat larger because we round up to the next size class」（01-1 の観測の 512 → 848 がこれ）
  - 「This CL also makes the growth monotonic (larger initial capacities make larger final capacities, which was not true before)」
  - 256 を選んだ理由: 非常に大きな slice まで append したときの再確保の合計回数が、変更前とほぼ同じになるようにした
- Go 1.18 のリリースノート: 「The built-in function `append` now uses a slightly different formula when deciding how much to grow a slice when it must allocate a new underlying array. The new formula is less prone to sudden transitions in allocation behavior.」

ここから言えること:
- 倍率は「コピーの回数」と「空き容量」のトレードオフで、標準ライブラリでも調整され続けている。
- 「初期容量が大きいほど最終容量も大きい（単調）」という性質が、変更前は成り立っていなかった。境目の急な変化は、予測しにくい挙動の原因になる。
- リリースノートは「少し違う式」としか書いていない。具体的な数値は、コミットメッセージとソースで確かめる必要がある。

確認した資料: https://github.com/golang/go/commit/2dda92ff6f9f07eeb110ecbf0fc2d7a0ddd27f9d、https://go.dev/doc/go1.18（2026-12-17）。CL のページは内容を取得できなかった。
