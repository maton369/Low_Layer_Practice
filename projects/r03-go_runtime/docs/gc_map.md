# Go のランタイム: GC と map（r03）

Go 1.27.5 の GC（並行の印付けと掃除）と、組み込みの map（SwissTable）を読みます。行番号は、`src/runtime/` と `src/internal/runtime/maps/` のこの版のものです。スケジューラは `go_runtime.md`。

## 1. GC の段階

`runtime/mgc.go` の冒頭のコメント（5〜75 行あたり）が、段階をまとめています【公式（コメント）の要約】。Go の GC は、**並行**（プログラムと同時に動く）・**正確**（型の情報でポインタを見分ける）・**印付けと掃除**（mark and sweep）・**世代別でない・動かさない**（non-generational・non-compacting）です。

```
  gcphase:   _GCoff                 _GCmark                              _GCmarktermination   _GCoff
             ─────────────────┬──────────────────────────────────────────┬────────────────────┬──────────────────
  世界:       動く             │STW│ 動く（印付けの仕事・割り当ての助け）     │STW│                │ 動く（掃除は少しずつ）
                              ① ②                                       ③                    ④
  ① 掃除の終わり（STW）: 掃除し残した span を掃除する
  ② 印付けの準備（STW の中）: gcphase を _GCmark に、write barrier を有効に、根の仕事を積む → 世界を再開
     印付け: 根（スタック・グローバル）を灰色に → 灰色を順に黒に（中のポインタを灰色に）
            新しく割り当てた物は、すぐ黒
  ③ 印付けの終わり（STW）: gcphase を _GCmarktermination → 後片付け → _GCoff、write barrier を無効に
  ④ 掃除: 白のまま残った物を、空きにする（割り当てのときと、裏の goroutine が少しずつ）
```

| 段 | `mgc.go` の行 | 関数 |
|---|---|---|
| 始め | 733 | `gcStart` |
| 印付けの worker を用意 | 817 | `gcBgMarkStartWorkers` |
| STW | 835 | `stopTheWorldWithSema` |
| 印付けへ | 898 | `setGCPhase(_GCmark)` |
| 世界を再開 | 930 | `startTheWorldWithSema` |
| 裏の印付け | 1766 | `gcBgMarkWorker`（`findRunnable` の 3448 行が、この G を選ぶ） |
| 印付けの終わりを判定 | 997 | `gcMarkDone`（1066 行で STW） |
| 印付けの終わり | 1360 | `gcMarkTermination`（1362 行 `setGCPhase(_GCmarktermination)`、1403 行 `setGCPhase(_GCoff)`） |
| 掃除 | 2065 | `gcSweep` |

## 2. write barrier（3 色の不変条件を守る）

並行に印付けをしている間も、プログラムはポインタを書き換えます。「黒（調べ終えた）物が、白（まだ見ていない）物を指し、ほかに誰も白を指していない」状態になると、白は生きているのに消されます。これを防ぐのが write barrier です。

`runtime/mbarrier.go:24〜60` のコメント【公式】:

```
writePointer(slot, ptr):
    shade(*slot)              // 上書きされる古い参照先を灰色に（Yuasa 型、削除の barrier）
    if 今のスタックが灰色:
        shade(ptr)            // 書き込む新しい参照先を灰色に（Dijkstra 型、挿入の barrier）
    *slot = ptr
```

- `shade(*slot)`: ヒープの唯一のポインタを、スタックに移して隠すのを防ぐ。
- `shade(ptr)`: スタックの唯一のポインタを、黒のヒープの物に移して隠すのを防ぐ。
- スタックを調べ終えて黒になったら、`shade(ptr)` は要らない。
- この組み合わせ（**hybrid barrier**）のおかげで、印付けの終わりにスタックを調べ直さずに済みます【推測: 「調べ直さない」ことの根拠の行は確かめていない】。

## 3. pacer: いつ GC を始めるか

**ヒープの目標**（`runtime/mgcpacer.go:1295`）【観測（ソース）】:

```go
gcPercentHeapGoal = c.heapMarked + (c.heapMarked+c.lastStackScan.Load()+c.globalsScan.Load())*uint64(gcPercent)/100
```

目標 = 前回の印付けで生きていた量 +（生きていた量 + スタック + グローバル）× GOGC / 100。GOGC=100（既定）なら、生きている量の約 2 倍まで、ヒープが育つのを許します。

**観測 4**（`run_observe.sh` の 4 節。約 64 MiB を生かしたまま、1 MiB のゴミを作り続ける）【観測】:

| GOGC | 生きている量（`#->#->#` の 3 つ目） | 目標（`# MB goal`） | 比 | GC の回数 |
|---|---|---|---|---|
| 100 | 71〜72 MB | 138〜144 MB | 約 2.0 倍 | 10 |
| 50 | 64〜65 MB | 96〜97 MB | 約 1.5 倍 | 20 |

- 目標は、上の式（スタックとグローバルは 0 MB と表示された）と合います。
- GOGC を半分にすると、GC の回数が倍になりました。メモリと CPU の取引です。
- 1 回の行（例: `0.023+0.23+0.037 ms clock`）は、`runtime/extern.go` の説明によると、STW の掃除の終わり＋並行の印付け＋STW の印付けの終わり、の実時間です。止める時間（1 つ目と 3 つ目）は、どちらも 0.1 ms 未満でした。

## 4. map（SwissTable）

`internal/runtime/maps/map.go` の冒頭のコメント【公式（コメント）の要約】:

| 用語 | 意味 |
|---|---|
| slot | キーと値の 1 組の置き場所 |
| group | 8 つの slot と、8 バイトの制御語（control word） |
| 制御語 | 1 バイトずつ、各 slot が「空・削除済み・使用中」か。使用中なら、ハッシュの下の 7 ビット（**H2**）を持つ |
| H1 | ハッシュの上の 57 ビット。どの group から探すかに使う |
| table | 1 つの SwissTable（group の配列） |
| directory | table の配列。ハッシュの上のビットで table を選ぶ（**拡張可能ハッシュ**、extendible hashing） |

```
  キー → ハッシュ（64 ビット）
          ├ 上のビット ─→ directory で table を選ぶ
          ├ H1（上 57 ビット）─→ table の中の、最初に見る group
          └ H2（下 7 ビット）─→ group の 8 つの制御バイトと、1 回の演算でまとめて比べる

  group: ┌────────────────── 制御語（8 バイト）──────────────────┐┌ slot 0 ┐┌ slot 1 ┐ … ┌ slot 7 ┐
         │ 0x35 │ 0x80(空) │ 0x12 │ 0xFE(削除) │ …                ││ k, v   ││        │   │        │
         └──────────────────────────────────────────────────────┘└────────┘└────────┘   └────────┘
          （値は説明のための例【簡略化】）
```

- **8 つを一度に比べる**: `group.go:153` `matchH2`。制御語の 8 バイトと、H2 を 8 つ並べた語を XOR し、ビットの演算で、一致したバイトの印だけを残します（161 行 `ctrlGroupMatchH2`、163〜166 行が arm64 用の別の式）。コメント: AMD64 では SIMD の命令で行う。7 ビットなので、1 つの slot あたり 1/128 の確率で偽の一致があり、キーを比べて確かめる。
- **探す順**: H1 で決めた group から、二次の探査（quadratic probing）で次の group へ。空の slot を持つ group に着いたら、キーは無い（table は 100% には埋めない）。
- **削除**: 満杯の group で削除したら、「空」ではなく「削除済み」（墓標、tombstone）にする。空にすると、その先に続く探査が早く止まってしまうから。
- **育つ**（`map.go:100〜102` のコメント）: 最初は table が 1 つ。上限（`maxTableCapacity`）までは、倍の大きさの table に置き換える。上限を超えると、table を 2 つに分ける（directory を倍にすることもある）。【推測】分けることで、大きな map でも、1 回の育ちで写し直す量が 1 つの table の分に抑えられる。

**前の実装との違い**: 以前の Go の map は、8 つの組の bucket と、あふれた bucket の連結リストでした【簡略化（前の版は読んでいない）】。【観測】1.27 の `runtime/map.go`（329 行）は、`internal/runtime/maps` を import して `make(map…)` などの入口をつなぐ薄い層で、前の実装の名前（`hmap`・`bmap`・overflow）は出てきません。

## 5. なぜこの形か・トレードオフ

- **GC を並行にする**: 止める時間を短くします（観測では 0.1 ms 未満）。代わりに、write barrier の費用と、印付けの CPU を払います。CPU の目標は 25%（`mgcpacer.go:39` `gcBackgroundUtilization = 0.25`）【観測（ソース）】。
- **動かさない**: ポインタを書き換えずに済み、cgo や unsafe との相性がよい。代わりに、断片化を、大きさごとの割り当て（size class）で抑えます。
- **GOGC**: 小さくすると、メモリは減るが GC が増える（観測 4）。
- **SwissTable**: 1 回の比べで 8 つを調べ、group は連続したメモリに置くので、cache に優しい。代わりに、繰り返しの間の追加・削除を正しく扱うための仕組みが複雑になりました（map.go のコメントの「Iteration is the most complex part」）。

## 確かめていないこと

- hybrid barrier で、印付けの終わりにスタックを調べ直さずに済む根拠の行。
- `maxTableCapacity` の値。

## 参考

- Go 1.27.5: `src/runtime/mgc.go`、`mbarrier.go`、`mgcpacer.go`、`extern.go`、`src/internal/runtime/maps/map.go`・`group.go`・`table.go`
- mgc.go のコメントが挙げる文献: Dijkstra ほか「On-the-fly garbage collection」（1978）、Jones の gchandbook.org【未確認: 読んでいない】
- Abseil の Swiss Table の設計の文書（map.go のコメントの URL）【未確認: 読んでいない】
