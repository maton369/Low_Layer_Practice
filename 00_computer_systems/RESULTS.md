# 00 computer_systems 計測・観測結果

## 00-1 整数の表現・ビット演算・エンディアン・文字エンコーディング（2026-12-17）

### 条件

- 環境: Docker（`lab`）、aarch64、カーネル 7.0.14-linuxkit（Docker Desktop on macOS）
- GCC 15.2.0、Clang 21.1.8、Go 1.27.5、Rust 1.100.1
- 実験コード: `experiments/00-1/`（`run.sh` で全部を再実行できる）
- 予測: 学習者の判断で省略した。予測との比較の代わりに、結果を見た後で理由を説明する

### 結果

| 予測 | 観測した結果 |
|---|---|
| 1-1 | int16 は −32768〜32767 |
| 1-2 | `1111 1110` は int8 で −2、uint8 で 254 |
| 1-3 | int8 の −1 を int16 に広げると `1111111111111111`（符号拡張） |
| 2-1 | 下の「UB と最適化」を参照 |
| 2-2 | Rust の `255u8 + 1`: debug は panic（`attempt to add with overflow`）、release は 0（折り返し） |
| 2-3 | Go の int32 で 2,000,000,000 + 2,000,000,000 = −294,967,296（4,000,000,000 − 2^32） |
| 3-1 | Go: `uint32(-1)` = 4294967295（0xffffffff）、`int64(-1)` = −1、`uint64(uint32(-1))` = 4294967295 |
| 3-2 | C: `uint8_t` 同士の `a + b` は **int** 型の 300。`uint8_t c = a + b` は 44（300 − 256） |
| 3-3 | Rust: `300i32 as u8` = 44、`u8::try_from(300i32)` = `Err(PosOverflow)` |
| 4-1 | Go: `-7 >> 1` = −4（負の無限大方向）、`-7 / 2` = −3（0 方向） |
| 4-2 | Go: `uint8 0b1000_0001 >> 1` = `01000000`（論理シフト）、`int8(u) >> 1` = `11000000`（算術シフト、−64） |
| 5-1 | `LittleEndian.PutUint32(0x0A0B0C0D)` → `0d 0c 0b 0a` |
| 5-2 | `00 00 01 BB` は BigEndian で 443、LittleEndian で 3137404928 |
| 5-3 | arm64 Linux の C で `((uint8_t*)&x)[0]`（x = 1）は 1 → リトルエンディアン |
| Q2-2 | C の `-1 < 0u` は 0（偽） |
| Q3 | `0x12345678` のメモリ上の並び: `78 56 34 12` |
| 6-1 | `"aé日😀"`: `len` = 10 バイト（1 + 2 + 3 + 4）、rune 数 = 4 |
| 6-2 | `range` の `i`: 0, 1, 3, 6（各文字の先頭のバイト位置） |
| 6-3 | Go の `"日本"[:2]` は `e6 97`（不正な UTF-8）で、端末には `�` と表示される。Rust の `&s[0..2]` は panic（`end byte index 2 is not a char boundary`）。release でも同じ |

### UB と最適化（予測 2-1）

`x = INT_MAX` を実行時に与えて、`x + 1 > x` を返す関数を呼んだ結果:

| コンパイラ | 書き方 | -O0 | -O2 | -O0 + UBSan |
|---|---|---|---|---|
| GCC 15.2 | `return x + 1 > x;` | 1 | 1 | **検出されない**（1） |
| GCC 15.2 | `int y = x + 1; return y > x;` | 0 | 1 | 検出される（0） |
| Clang 21.1 | `return x + 1 > x;` | 0 | 1 | 検出される（0） |
| Clang 21.1 | `int y = x + 1; return y > x;` | 0 | 1 | 検出される（0） |

観測した事実:
- GCC の `-O0` のアセンブリに加算命令がなく、`mov w0, 1` で 1 を返している。
- `gcc -O0 -fdump-tree-original` の出力でも、関数本体がすでに `return 1;` になっている。これは構文解析の直後の段階で、最適化パスより前にあたる。
- -O0 で 0 が出る組み合わせでは、実際に加算が実行されて INT_MIN に折り返している。

考察:
- 「最適化しなければ UB は起きない（ハードウェアのとおり折り返す）」は誤り。GCC は `-O0` でも、`x + 1 > x` のような式の形を構文木の段階で畳み込む。UB は最適化レベルではなく、**コンパイラと式の書き方**で結果が変わる。
- UBSan は、実行時に実際に行われた演算しか検査しない。コンパイル時に畳み込まれた UB は検出できない。Sanitizer で何も出なかったことは、UB がないことの証明にならない。
- 推測（未検証）: GCC のこの畳み込みは、符号付きオーバーフローが起きない前提で比較式を簡約するもの（GCC の `fold` 系の処理）と考えられる。どの規則によるかは GCC のソースで確かめていない。

### ZigZag の 2 つの書き方の機械語（`experiments/00-1/zigzag-asm/`）

条件: Go 1.27.5、arm64、`go build -gcflags=-S`（既定の最適化）

| 書き方 | 命令 | 分岐命令 |
|---|---|---|
| `uint64(v<<1) ^ uint64(v>>63)`（wire.go） | `ASR`、`EOR`（シフト付きオペランド）、`RET` | なし |
| `if x < 0 { ux = ^ux }`（encoding/binary） | `ADD`、`MVN`、`CMP`、`CSEL`、`RET` | なし（`CSEL` による条件付き選択） |

考察: ソースの `if` が分岐命令にならなかった。実行時間は計測していない。

### wire.Uvarint と encoding/binary.Uvarint の境界入力（2026-12-17）

| 入力 | encoding/binary | wire |
|---|---|---|
| `FF`×9 + `80` | `n=0`（入力不足） | `ErrOverflow` |
| `FF`×9 + `02` | `n=-10` | `ErrOverflow` |
| `80`×1000 | `n=-11` | `ErrOverflow` |

解釈は `00-1_walkthrough.md` の後半。

### Step 7: デコード速度とアロケーション（2026-12-17）

条件:
- `exercises/00-1-wire/wire_bench_test.go`、`go test -run='^$' -bench=. -benchmem -count=10`、benchstat（golang.org/x/perf v0.0.0-20261209194708-331cfee220ce）で集計
- Docker（`lab`）、arm64、10 CPU、Go 1.27.5。ホストの他の処理と VM の影響を受けるため、絶対値ではなく同じ実行内の相対比較として扱う
- 値は中央値。± は 95% 信頼区間の幅（benchstat の表記）

仮説:
1. 固定長は varint より速い
2. varint のデコード時間はバイト数にほぼ比例して増える
3. wire と encoding/binary は、アルゴリズムが同じなのでほぼ同じ速度

| ベンチマーク | 時間/op | B/op | allocs/op |
|---|---|---|---|
| Uint32BE | 3.40ns ±2% | 0 | 0 |
| Uvarint wire / stdlib 1B | 3.53ns ±8% / 3.41ns ±6% | 0 | 0 |
| Uvarint wire / stdlib 2B | 3.53ns ±4% / 3.55ns ±24% | 0 | 0 |
| Uvarint wire / stdlib 5B | 7.32ns ±11% / 4.85ns ±3% | 0 | 0 |
| Uvarint wire / stdlib 10B | 12.63ns ±1% / 8.31ns ±5% | 0 | 0 |
| AppendUvarint nil-dst | 17.57ns ±2% | 8 | 1 |
| AppendUvarint reused-dst | 3.43ns ±6% | 0 | 0 |

結果:
- 仮説 1: 1〜2 バイトの varint は固定長と差がない（3.4〜3.5ns）。差が出るのは 5 バイト以上。**部分的に支持**。
- 仮説 2: 1B と 2B は同じで、5B・10B で増える。少ないバイト数では、関数呼び出しなどの一定のコストが支配的と考えられる（推測）。**部分的に支持**。
- 仮説 3: **棄却**。wire は 5B で 1.5 倍、10B で 1.5 倍遅い。原因は `EXERCISES.md` の Investigate 演習で調べる。
- 戻り値のスライスを使い回すと、確保が 1 回 → 0 回になり、時間は約 1/5 になった。`Append` 形式のインターフェースにした理由（`DESIGN.md`）が計測で確かめられた。

### Investigate: wire.Uvarint が遅い原因（2026-12-17）

条件は Step 7 と同じ。10 バイトの入力（MaxUint64）。

| 版（`experiments/00-1/uvarint-variants/`） | 時間/op | leaf |
|---|---|---|
| base（最初の wire.go） | 12.60ns ±1% | いいえ |
| uintShift（シフト量を uint の累積変数に） | 11.38ns ±2% | はい |
| checkLast（10 バイト目の検査を最後のバイトだけに） | 10.67ns ±1% | いいえ |
| both | 8.30ns ±1% | はい |
| encoding/binary | 8.23ns ±2% | — |

修正後の wire.go（`i == 9` の検査を継続ビットの分岐に移した版）:

| | wire | encoding/binary |
|---|---|---|
| 1B | 3.38ns ±0% | 3.41ns ±2% |
| 2B | 3.44ns ±4% | 3.39ns ±2% |
| 5B | 4.80ns ±2% | 5.29ns ±4% |
| 10B | 8.24ns ±0% | 8.26ns ±3% |

観測した事実: 最初の版は `int` のシフト量（`7*i`）のために、乗算・負のシフト量の検査（`TBNZ` → `runtime.panicshift`）が入り、leaf でなくなっていた。考察と手順は `00-1_walkthrough.md` の「Investigate の解説」。
5B で wire が速く見えるのは、信頼区間（±2〜4%）と 2 つの実装の違い（エラーの返し方）を考えると、差があるとは言えない。

### 解説の訂正

`00-1_principles.md` §2 の「最適化なし（`-O0`）では折り返して見える」は、GCC には当てはまらなかった。観測に合わせて本文を直した。
