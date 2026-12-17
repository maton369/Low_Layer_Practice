# 01-3 解説: 線形探索のハッシュ表、Go の Swiss Table、偏ったキーによる性能劣化

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 01-3、数値は `RESULTS.md` の 01-3。

---

## 1. Build: `exercises/01-3-hashmap/src/lib.rs`

### 探索・挿入

```rust
let mut i = hash as usize & mask;          // home
loop {
    match &self.slots[i] {
        None => return None,                // 空き枠に当たったら、このキーはない
        Some(e) if e.hash == hash && e.key == *k => return Some(i),
        Some(_) => i = (i + 1) & mask,      // 次の枠へ（端で先頭に戻る）
    }
}
```

- 要素ごとにハッシュ値を保存している（`Entry.hash`）。比較の前にハッシュ値で絞れるうえ、伸ばすときと削除のときに計算し直さなくてよい。Swiss Table の制御バイト（ハッシュの 7 ビット）は、この考えを 1 バイトに縮めたもの。
- 挿入で使用率が 7/8 を超えるなら、先に容量を 2 倍にして全要素を置き直す（`grow`）。

### 削除: 最初の実装の誤り

最初の実装は「穴の次の要素が home にいたら止める」としていた。ランダム操作のテスト（std の `HashMap` と照合）が、存在するはずのキーを `insert` が見つけられず None を返す失敗を出した。

```
容量 8。A（home 0）を位置 0、B（home 1）を位置 1、C（home 0、A に押し出された）を位置 2 に置く。
A を削除 → 穴は 0。次の B は home にいるので止まる。
C は位置 2 のまま。C を探すと home 0（穴、空き枠）で止まり「ない」と判断する。
```

「home にいる要素に当たったら止める」は、要素が home からの距離の順に並ぶ Robin Hood ハッシュでだけ成り立つ。普通の線形探索では、home にいる要素の後ろに、穴より前を home とする要素がありうる。

正しい手順（Knuth TAOCP 6.4 の Algorithm R）: 空き枠に当たるまで進み、各要素 e について「e の home から e の位置までの距離 ≥ 穴から e の位置までの距離」（home が穴と同じか穴より前）なら、e を穴に移して e の位置を新しい穴にする。

```rust
let mut j = hole;
loop {
    j = (j + 1) & mask;
    let Some(e) = &self.slots[j] else { break };
    if self.distance(e.hash, j) >= j.wrapping_sub(hole) & mask {
        self.slots[hole] = self.slots[j].take();
        hole = j;
    }
}
```

テストについて:
- すべてのキーを同じハッシュ値にするテストは、最初の実装でも通っていた。全員の home が同じだと、この誤りは起きない。最悪の衝突を試すだけでは足りず、home が混ざった状態のランダム操作が必要だった。
- 誤りを直した後、上の A・B・C の配置をそのまま再現する回帰テスト（`remove_moves_entry_past_one_that_sits_at_its_home`）を加えた（修正前のコードで失敗することは確かめていない）。

### 理論値との比較

`cargo run --release --bin probe` の結果（既定の `RandomState`（SipHash）、連番のキー）: 平均距離は α = 0.5 / 0.75 / 0.875 で 0.50 / 1.50 / 3.47。Knuth の式から 1 を引いた 0.50 / 1.50 / 3.50 とほぼ一致した。最大距離は 31 / 211 / 536 で、平均よりはるかに大きい。平均では見えない、一部のキーだけの遅さ（テールレイテンシ）になる。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | 縮める操作がない。大量に削除しても容量は戻らない |
| 改善すべき | `find` は表を 1 周したら止めるが、使用率の上限があるので空き枠が必ずある。1 周の上限は保険で、到達しない |
| 任意 | 反復（すべての要素を返す）がない |
| 問題なし | 使用率の上限、ハッシュ値の保存、削除後も探索の不変条件を保つ（ランダム操作で確認）、既定のハッシュが乱数の鍵を持つ |

---

## 2. Read: Go の map（`src/internal/runtime/maps/`、Go 1.27.5）

### 設計の要約（`map.go` の先頭コメント）

- 「The map design is based on Abseil's "Swiss Table" map design ... with additional modifications to cover Go's additional requirements」
- 用語: Slot（キーと値 1 組）、Group（8 個の slot と制御語）、Control word（8 バイト。各 slot が空・削除済み・使用中か、使用中ならハッシュの下位 7 ビット H2）、H1（ハッシュの上位 57 ビット）、Table（1 つの Swiss Table）
- 1 つの table の上限は `maxTableCapacity = 1024`（`table.go`）。それを超えたら table を 2 つに分ける。どの table を使うかはハッシュの上位ビットで選ぶ（directory、extendible hashing）。

### 制御バイトを 8 個同時に比べる（`group.go`）

```go
ctrlEmpty   ctrl = 0b10000000
ctrlDeleted ctrl = 0b11111110      // 墓標
bitsetLSB   = 0x0101010101010101   // 各バイトの最下位ビット

func ctrlGroupMatchH2(g ctrlGroup, h uintptr) bitset {
	v := uint64(g) ^ (bitsetLSB * uint64(h))   // h を 8 バイトすべてに並べて xor → 一致したバイトが 0 になる
	...
	return bitset(((v - bitsetLSB) &^ v) & bitsetMSB)  // 0 のバイトの最上位ビットだけを立てる
}
```

- `bitsetLSB * h` は h（7 ビット）を 8 バイトすべてに複製する（00-1 の掛け算によるビットの複製）。制御語と xor すると、H2 が一致したバイトだけが 0 になる。
- `(v − 0x01…01) &^ v` の最上位ビットは「そのバイトが 0 だった」ことを表す（0 から 1 を引くと借りが出て最上位ビットが立つ）。8 個の比較を、64 ビットの整数演算 3〜4 回で行う（SWAR: SIMD within a register）。
- コメントにあるとおり、この方法は特定の並び（2^N の後に 2^N+1）で誤検出がありうる。誤検出は、その後のキーの比較で除かれるので正しさには影響しない。arm64 向けには別の式を使っている（`goarch.IsArm64` の分岐）。
- 使用中の制御バイトは最上位ビットが 0（H2 は 7 ビット）、空と削除済みは最上位ビットが 1。H2 と一致することはない。

### 01-3 の Build との比較

| | Build（線形探索） | Go の map |
|---|---|---|
| 探索の単位 | 1 枠ずつ | 8 枠のグループ（制御バイトで候補を絞る） |
| 比較の前の絞り込み | 64 ビットのハッシュ値を比べる | 7 ビットの H2 を 8 個同時に比べる |
| 削除 | 後ろを詰める | 墓標（グループに空きがあれば直接空にする） |
| 伸ばし方 | 全体を 2 倍にして全要素を置き直す | 1024 要素の table ごとに分割（1 回の挿入の最大の手間を抑える） |
| 使用率の上限 | 7/8 | 7/8（`maxAvgGroupLoad = 7`、グループの 8 枠のうち平均 7） |

---

## 3. Investigate: ある取引先のデータだけ、同じ件数なのに集計が数百倍遅い

`experiments/01-3/go/hashdos/`。

### 症状

ユーザー ID ごとの件数を、自作の開番地法のハッシュ表で数える集計処理。各 5 万件で、取引先 A（連番の ID）は 1.4 ms、取引先 B（ランダムな ID）は 2.6〜4.0 ms、取引先 C は 122〜125 ms かかった。

### 仮説と検証

1. **C のデータだけ件数が多い**: どれも 5 万件。違う。
2. **衝突が多い**: 探索で調べた枠の数を数えた。A は平均 1.0、B は 1.4、C は **907.4**。
3. **なぜ C だけ衝突するか**: C の ID はシャード番号を下位ビットに持つ設計で、4096 刻み（`i << 12`）。ハッシュ関数は ID をそのまま返し（identity）、位置は `ハッシュ値 & (容量 − 1)`。容量が 4096 以下の間は、すべての ID が位置 0 に集まる。容量が大きくなっても、使えるのは 4096 の倍数の位置だけで、表の 1/4096 しか使えない。

連番の A が最も速いのは、identity では連番が隣り合う位置にきれいに並び、衝突もなくキャッシュにも優しいため。「連番でテストしたら速かった」は、ハッシュ関数の良さの証拠にならない。

### 根本原因と修正

- 原因: ハッシュ関数がキーの下位ビットの偏りをそのまま位置に使っていた。
- 修正: 掛け算で混ぜる（Fibonacci hashing。2^64 / 黄金比 に近い奇数を掛け、上位ビットを xor-shift で下位に戻す）。C の平均探索長は 1.1、2.3〜3.3 ms になった。標準の map は C で 2.9 ms。
- 外部から来るキー（ユーザー入力、他社の ID）を扱うなら、混ぜるだけでなく、乱数の鍵を持つハッシュにする（§Principles の HashDoS）。Fibonacci hashing は鍵を持たないので、意図的に衝突させるキーを作れる。

### 再発防止

- 自作のハッシュ表を導入する前に、標準の map と比べて本当に必要かを測る（今回、標準の map は修正後の自作と同程度だった）。
- ベンチマークのキーを連番だけにしない。ランダム、一定の刻み（2 のべき乗）、実データの分布を含める。
- 探索長（またはそれに当たる指標）を観測できるようにしておく。平均の処理時間だけでは「特定の入力だけ遅い」に気づきにくい。

---

## 4. Step 8: 実務の変更を読む（Go 1.24 の Swiss Table の map）

- Go ブログ「Faster Go maps with Swiss Tables」（Michael Pratt、2025-02-26）
  - 「each group has a 64-bit control word for metadata. Each of the 8 bytes in the control word corresponds to one of the slots in the group.」「This operation is very powerful, as we have effectively performed 8 steps of a probe sequence at once, in parallel.」
  - Abseil との違い: 「the Abseil (C++) Swiss Table design assumes all at once growth」。Go は「Go is frequently used for latency-sensitive servers, so we don't want operations on built-in types that can have arbitrarily large impact on tail latency.」として、map を最大 1024 要素の table に分け、「the upper bound for a single insertion is the latency of growing a 1024-entry table into two 1024-entry tables, copying 1024 entries」とした。
  - 性能: 「In microbenchmarks, map operations are up to 60% faster than in Go 1.23. ... some edge cases do regress compared to Go 1.23. Overall, in full application benchmarks, we found a geometric mean CPU time improvement of around 1.5%.」
- Go 1.24 のリリースノート: Swiss Table の map を含むランタイムの改善で「decreased CPU overheads by 2–3% on average」。`GOEXPERIMENT=noswissmap` で無効にできる（1.24 の時点）。

ここから言えること:
- 01-1 の動的配列と同じく、「全体を一度に伸ばす」は 1 回の操作の遅延（テールレイテンシ）を大きくする。Go は、平均の速さだけでなく 1 回の操作の上限を設計の条件にした。
- マイクロベンチマークの「最大 60%」と、実アプリケーションの「約 1.5%」は大きく違う。map が全体の処理時間に占める割合が小さいため。改善の数値は、どの範囲で測ったかと合わせて読む。

確認した資料: https://go.dev/blog/swisstable、https://go.dev/doc/go1.24（2026-12-17）。
