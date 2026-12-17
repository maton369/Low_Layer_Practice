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

## 00-2 浮動小数点（2026-12-17）

### 条件

- 環境は 00-1 と同じ（Docker `lab`、aarch64、GCC 15.2.0、Clang 21.1.8、Go 1.27.5、Rust 1.100.1）
- 実験コード: `experiments/00-2/`（`run.sh` で全部を再実行できる）
- 予測: 学習者の選択によりエージェントが実演（`AGENTS.md` §2）

### 結果（`00-2_principles.md` の節番号）

| 節 | 観測した結果 |
|---|---|
| §2 | 1.0 = `0x3ff0000000000000`、0.75 = `0x3fe8000000000000`、0.1 = `0x3fb999999999999a`（仮数が `1001` の繰り返しで、最後が切り上げで `1010`）、−0 = `0x8000000000000000`、+Inf = `0x7ff0000000000000`、Go の `math.NaN()` = `0x7ff8000000000001`、最小の非正規化数 = `0x0000000000000001`（5e−324） |
| §3 | `0.1 + 0.2 == 0.3` は false。保存値: 0.1 → 0.1000000000000000055511151231257827…、0.2 → 0.2000000000000000111…、0.3 → 0.2999999999999999888…。和は 0.3000000000000000444…で、**0.3 の保存値の次の float64 と一致**（`math.Nextafter(0.3, 1) == a+b`） |
| §4 | `2^53 + 1 == 2^53`、`1e16 + 1 == 1e16`、float32 の `2^24 + 1 == 2^24` はすべて true。1 の次の値との差 = 2^−52、2^53 の次の値との差 = 2 |
| §5 | NaN は `==`・`<`・`>` すべて false、`!=` だけ true。`+0 == −0` は true、`1/+0 = +Inf`、`1/−0 = −Inf`。map に NaN を 2 回入れると len = 2 で、取り出せない。`sort.Float64s` は `[NaN 1 2 3]`。`json.Marshal(NaN)` は `json: unsupported value: NaN` |
| §6 | `(0.1+0.2)+0.3 = 0.6000000000000001`、`0.1+(0.2+0.3) = 0.6` |
| §6 FMA | x = 1 + 2^−30 で `x*x − 1`: Go arm64 は 1.8626451500983188e−09（FMA。正確な値 2^−29 + 2^−60 を丸めた値）、`float64(x*x) − 1` は 1.862645149230957e−09（= 2^−29）。アセンブリと C・Rust の結果は `00-2_principles.md` §6 の表 |
| §7 | Go arm64: `int64(1e300)` = 9223372036854775807、`int64(−1e300)` = −9223372036854775808、`int64(NaN)` = 0。`int64(float64(2^53+1))` = 9007199254740992（1 減る）。Rust の `as` も同じ値（飽和、NaN は 0）。C は GCC・Clang とも最大値を返したが、未定義動作。検出は Clang の `-fsanitize=undefined` と GCC の `-fsanitize=float-cast-overflow` だけ |
| §9 | `{"id": 9007199254740993}` を `map[string]any` にデコードすると float64 の 9007199254740992。`UseNumber` では `json.Number` の 9007199254740993、int64 のフィールドでは 9007199254740993 |
| Rust | `f64::NAN == x` はコンパイラが警告する（lint `invalid_nan_comparisons`）。`sort_by(total_cmp)` は `[-0.0, 0.0, 1.0, 2.0, 3.0, NaN]`（全順序。−0 < +0、正の NaN は最後） |

### 考察

- 0.1 + 0.2 のずれは、保存値を正しく丸めて足した結果がちょうど 1 ULP ずれた点になったもので、CPU の誤差ではない（Step 1 の Q3 の誤解の訂正）。
- FMA の有無は、言語仕様（Go は許す、Rust は許さない、C はコンパイラとモード次第）と、ターゲットの命令セット（amd64 v1 には FMA 命令がない）の両方で決まる。数値計算の結果をプラットフォーム間で一致させたいなら、Go では `float64(x*y)` のように明示的に丸める。
- GCC の `-fsanitize=undefined` だけでは、浮動小数点→整数の未定義動作を見逃す。

### Build（`exercises/00-2-floatbits/`）

`cargo fmt --check`、`cargo clippy --all-targets -- -D warnings`、`cargo test`（5 件）が通過。擬似乱数のビット列 10 万件で、往復（全ビット一致）と種類の判定が `f64::classify` と一致した。`ulp_distance(0.1+0.2, 0.3) == 1`。

### Investigate: アーキテクチャによる違い（`experiments/00-2/investigate/`）

条件: Go 1.27.5、`CGO_ENABLED=0` の静的リンク。arm64 は `lab` でネイティブ実行、amd64 は `lab-amd64`（`ubuntu:26.04` の linux/amd64 イメージ）でエミュレーション実行。エミュレーション環境の `/proc/cpuinfo` には `fma` と `avx2` があった。

| | arm64 | amd64 v1 | amd64 v3 |
|---|---|---|---|
| `x*x − 1`（暗黙の FMA の可能性あり） | `0x3e20000000200000` | `0x3e20000000000000` | `0x3e20000000200000` |
| `float64(x*x) − 1` | `0x3e20000000000000` | 同左 | 同左 |
| `int64(1e300)` | 9223372036854775807 | −9223372036854775808 | −9223372036854775808 |
| `int64(NaN)` | 0 | −9223372036854775808 | −9223372036854775808 |
| `toInt64Checked`（1e300, NaN, 2^63, 2^63 の 1 つ前, −2^63） | 拒否, 拒否, 拒否, 9223372036854774784, −9223372036854775808 | 同左 | — |
| 素朴な範囲検査 `f <= math.MaxInt64` が 2^63 を通すか | 通す | 通す | — |

### Step 8: Go Issue #81589 の手元確認（`experiments/00-2/flate-repro/`）

| | arm64 | amd64 v1 |
|---|---|---|
| `mFastLog2(1..10^6)` の出力の SHA-256 | `59c6cf1a…` | `fd439663…`（**不一致**） |
| `mFastLog2` の命令 | `FMADDS`, `FNMSUBS`, `FADDS` | `MULSS`, `ADDSS`, `SUBSS` |
| 自作 1MiB テキストの flate 出力（レベル 1〜9） | 全レベル一致 | 全レベル一致 |

考察: 関数の出力はアーキテクチャで違うが、この入力では圧縮結果を変えるほどではなかった。Issue の報告者の入力では変わる（未確認、Issue 本文による）。

## 00-3 アセンブリ・呼び出し規約・スタックフレーム（2026-12-17）

### 条件

- Docker `lab`（aarch64、Ubuntu 26.04）。gcc 15.2.0、clang 21.1.8、Go 1.27.5、rustc 1.100.1
- x86-64 は `clang --target=x86_64-linux-gnu -DNO_MAIN -O1 -S` で生成して読んだだけ（実行していない）
- 実行: `experiments/00-3/run.sh`、`experiments/00-3/investigate/run.sh`、`exercises/00-3-asm/run.sh`

### 結果

| 観測 | AArch64（gcc -O1） | x86-64（clang -O1） | Go（arm64） | Rust（arm64、-O） |
|---|---|---|---|---|
| 引数 3 個 | x0〜x2 | rdi, rsi, rdx | R0〜R2 | x0〜x2（`extern "C"`） |
| 引数 9・10 個目 | `[sp]`・`[sp+8]` | 7 個目から `8(%rsp)`〜 | — | — |
| 呼び出しをまたぐ値 | x19（保存・復元） | rbx（push・pop） | スタック（`main.x(FP)`） | — |
| 24 バイトの構造体の戻り値 | x8 が指す先 | rdi が指す先、rax にアドレス | — | — |
| 戻り値 2 個 | — | — | R0・R1 | x0・x1（タプル。Rust ABI は不安定） |
| 割り算の検査 | — | — | `b == 0` だけ | `b == 0` と `MIN / -1` |
| プロローグ | `stp x29, x30, [sp, #-N]!` | `push`（必要なときだけ） | スタック伸長の検査 + R30・R29 の保存 | `stp x29, x30` |

- gcc -O1 の AArch64 は `fact` を再帰のまま残し、clang -O1 の x86-64 はループに変換した（末尾でない再帰でも、掛け算の結合則を使って変換できる）。
- Ubuntu の gcc（arm64）の既定の出力には `paciasp`（ポインタ認証）がなかった。一方、glibc は gdb のバックトレースに `[PAC]` と表示され、ポインタ認証付きでビルドされている。
- gdb: `fact(1)` で止めると、x29 の連鎖は `[前の x29, fact+32]` × 3 → `[…, main+…]` とたどれた。

### Build（`exercises/00-3-asm/`）

- gcc・clang × `-O0`・`-O2`、ASan・UBSan 付きで全テスト成功（乱数 1000 回、計 18471 要素）
- Red: 実装前はリンクエラー（`undefined reference to sum_u64`）
- 保存を省いた版（`-DBROKEN_NO_SAVE`）: `-O0`・`-O2` とも ASan が SEGV を検出して失敗（WRITE / READ）。テストは規約違反を検出できる

### Investigate（`experiments/00-3/investigate/`）

| 構成 | 40 文字の入力 |
|---|---|
| `-U_FORTIFY_SOURCE -fno-stack-protector` | 何も表示されず exit=135（SIGBUS）。`stdbuf -oL` では `name: …`・`handled` の後に SIGBUS。pc = 0x0041414141414141 |
| Ubuntu の既定（`_FORTIFY_SOURCE=3`、`-fstack-protector-strong`） | `*** buffer overflow detected ***`、exit=134 |
| `-U_FORTIFY_SOURCE` のみ | `*** stack smashing detected ***`、exit=134。フレームの配置が変わり、canary が `[sp+24]`、`[x29, x30]` が `[sp+32]` |
| ASan | `stack-buffer-overflow`、`WRITE of size 41`、`[32, 48) 'buf'` |
| 修正版（`fixed.c`） | `name too long (max 15)`、exit=1。15 文字は正常 |

### 考察

- 観測した事実: AArch64 の gcc（スタックプロテクタなし）は `[x29, x30]` をフレームの最下部に置くため、ローカル配列のあふれは呼び出し元のフレームを壊し、症状は 1 つ上の関数の `ret` で出た。
- 推測: SIGBUS は分岐先の 4 バイト境界違反、pc の上位 8 ビットが 0 なのは Top Byte Ignore による（カーネルのソースは未確認）。
