# 00 computer_systems 設計メモ（Mini-RFC）

## 00-1 バイナリエンコーダ・デコーダ（`exercises/00-1-wire/`）

状態: 初期段階のため、エージェントが案を作成した（2026-12-17）。

### 解決する問題

整数を、別のプロセス・別のマシン・ファイルに渡せるバイト列にする。メモリ上の表現（CPU のエンディアン・型の幅）に依存せず、読み手が同じ値を復元できる必要がある。
実務では、ネットワークプロトコルのヘッダ（固定長・ビッグエンディアン）と、protobuf のような可変長エンコーディング（varint）がこれにあたる。

### 要求仕様

1. **固定長**: uint32 をビッグエンディアンの 4 バイトにし、4 バイトから uint32 に戻す。
2. **varint**: uint64 を 1〜10 バイトの可変長にし、戻す。小さい値ほど短くなる。
3. **ZigZag**: int64 を、絶対値の小さい負数も短い varint になるように uint64 へ写像し、戻す。
4. デコードは、どんなバイト列を渡しても panic しない。不正な入力はエラーで返す。

### 形式

固定長（ビッグエンディアン）: 最上位バイトを先頭に置く。`0x0A0B0C0D` → `0A 0B 0C 0D`。

varint（unsigned LEB128。protobuf の base 128 varint と同じ形式）:
- 値を下位から 7 ビットずつに区切り、**下位のグループから順に** 1 バイトずつ出力する。
- 各バイトの最上位ビット（MSB）は継続ビット。後ろにまだバイトが続くなら 1、最後のバイトなら 0。

```
300 = 0b1_0010_1100
7 ビットずつ（下位から）: 010_1100 | 000_0010
1 バイト目: 1 010_1100 = 0xAC   （続きがあるので MSB = 1）
2 バイト目: 0 000_0010 = 0x02   （最後なので MSB = 0）
→ AC 02
```

uint64 は 64 ビットなので、最大で 10 バイト（7 × 9 = 63 ビット + 1 ビット）。10 バイト目に入るのは 1 ビットだけ。

ZigZag: 0, −1, 1, −2, 2, … を 0, 1, 2, 3, 4, … に対応させる。符号ビットを最下位に移す変換で、00-1 で扱った算術シフトを使って分岐なしで書ける（考え方はヒントとして `EXERCISES.md` に置く）。

### インターフェース

```go
package wire

var (
	ErrShortBuffer = errors.New("wire: short buffer") // 固定長の入力が足りない
	ErrTruncated   = errors.New("wire: truncated varint") // 継続ビットが 1 のまま入力が終わった
	ErrOverflow    = errors.New("wire: varint overflows uint64")
)

func AppendUint32BE(dst []byte, v uint32) []byte
func Uint32BE(src []byte) (uint32, error)

func AppendUvarint(dst []byte, v uint64) []byte
func Uvarint(src []byte) (v uint64, n int, err error) // n は読んだバイト数

func ZigZagEncode(v int64) uint64
func ZigZagDecode(u uint64) int64
```

`Append` 形式にした理由: 呼び出し側が確保したバッファの後ろに追記でき、複数の値を連結するときに中間のスライスを確保しなくて済む（Go 標準ライブラリの `binary.AppendUvarint`、`strconv.AppendInt` と同じ流儀）。

### 不変条件

- 任意の v について `Uvarint(AppendUvarint(nil, v))` は `(v, len, nil)` を返す。`Uint32BE`・`ZigZag` も同様に往復で値が変わらない。
- `AppendUvarint` は最短のバイト列を出力する（最後のバイトは 0x00 ではない。ただし v = 0 は `00` の 1 バイト）。
- `Uvarint` が成功したとき、`1 <= n <= 10`。読むのは `src[:n]` だけで、それより後ろは見ない。
- デコード関数は入力を書き換えない。どんな入力でも panic しない。

### 代替設計

| 案 | 内容 | 採用しない理由 |
|---|---|---|
| 固定長のみ | すべて 8 バイトで送る | 小さい値が多いデータ（ID の差分、長さ、タグ）で容量が数倍になる |
| ビッグエンディアンの varint | 上位グループから出力する | 復号のとき、全体の長さが分かるまで値を組み立てられない。LEB128 は読みながら下位から足し込める |
| 先頭バイトで長さを示す形式（UTF-8 型） | 先頭の数ビットで全長を示す | 長さが先に分かり分岐予測に有利だが、protobuf・DWARF・WebAssembly で広く使われる LEB128 を学ぶほうが既存実装の読解につながる |
| 負数を 2 の補数のまま varint にする | ZigZag を使わない | −1 が 0xFFFF…FF になり、常に 10 バイトになる |

### 採用理由

varint（LEB128）は protobuf、Go の `encoding/binary`、DWARF（デバッグ情報）、WebAssembly のバイナリ形式などで使われている。自作した後で Go の実装を読み、違いを比べられる。

### トレードオフ

- varint は小さい値で短いが、1 バイトずつ継続ビットを調べる分岐が入り、固定長より復号が遅い。大きな値（2^56 以上）は固定長の 8 バイトより長くなる。
- 最短でない表現（例: 1 を `81 00` と書く）を受け付けるかどうか: このデコーダは受け付ける（Go 標準ライブラリと protobuf の一般的なデコーダに合わせる）。同じ値に複数の表現があると、バイト列の比較で等価性を判定する用途（署名・ハッシュ）では問題になる。

### 障害時の挙動

| 入力 | 結果 |
|---|---|
| `Uint32BE` に 4 バイト未満 | `ErrShortBuffer` |
| varint の継続ビットが 1 のまま入力が尽きた | `ErrTruncated`、`n = 0` |
| 10 バイトを超える、または 10 バイト目が 1 より大きい | `ErrOverflow`、`n = 0` |

### 検証方法

- 既知のベクトルのテーブルテスト（`0 → 00`、`300 → AC 02`、`MaxUint64 → FF×9 01` など）
- 往復のテスト（境界値: 0、2^7 − 1、2^7、2^14、2^63、MaxUint64、MinInt64、MaxInt64）
- Go 標準ライブラリ `binary.AppendUvarint` との出力の一致
- Fuzzing（`go test -fuzz`）: 任意のバイト列で panic しないこと、任意の uint64 で往復すること

## 00-2 float64 の分解と組み立て（`exercises/00-2-floatbits/`、Rust）

状態: 学習者の選択でエージェントが設計・実装する（2026-12-17、`AGENTS.md` §2）。

### 解決する問題

float64 のビット列から、符号・指数・仮数を取り出して種類（0・非正規化数・正規化数・無限大・NaN）を判定し、値を「整数 × 2 のべき乗」として正確に表す。2 つの float64 の間にいくつの表現可能な値があるか（ULP 距離）を数え、「近い値どうしの比較」を誤差の許容量ではなく ULP で表せるようにする。

### 要求仕様

1. `f64` を符号（1 ビット）・指数（11 ビット、バイアス付きの生の値）・仮数（52 ビット）に分解し、逆に組み立てる。往復で全ビットが一致する（NaN のペイロードも保つ）。
2. 分解した値から種類を判定する。
3. 有限の値を、`(−1)^s × m × 2^k`（m は 53 ビット以下の整数）として正確に表す。
4. 2 つの有限の値の ULP 距離を返す。+0 と −0 の距離は 0。NaN が含まれるときは `None`。
5. 標準ライブラリの `to_bits` / `from_bits` 以外の浮動小数点関数（`classify`、`next_up` など）は実装に使わない（テストでの答え合わせにだけ使う）。

### インターフェース

```rust
pub struct Parts { pub negative: bool, pub biased_exponent: u16, pub fraction: u64 }
pub enum Class { Zero, Subnormal, Normal, Infinite, Nan }

pub fn decompose(x: f64) -> Parts
pub fn compose(p: Parts) -> f64
pub fn classify(p: &Parts) -> Class
pub fn integer_scaled(x: f64) -> Option<(bool, u64, i32)> // (負か, m, k)。無限大と NaN は None
pub fn ulp_distance(a: f64, b: f64) -> Option<u64>
```

### データ構造とアルゴリズム

- 分解: `to_bits()` で u64 にして、シフトとマスクで 3 つの欄を取り出す（00-1 と同じ操作）。
- `integer_scaled`: 正規化数は m = 2^52 | fraction、k = e − 1075（= e − 1023 − 52）。非正規化数は m = fraction、k = −1074。
- `ulp_distance`: ビット列を「値の順序と同じ順序の整数」に写してから差をとる。正の数はビット列のまま、負の数は符号を除いた値の符号を反転する。こうすると +0 と −0 が同じ 0 に写り、隣り合う float64 は隣り合う整数になる。

```
… −最小非正規化数 → −1、 ±0 → 0、 +最小非正規化数 → 1、 …、 +最大値 → 0x7FEF_FFFF_FFFF_FFFF
```

### 不変条件

- `compose(decompose(x)).to_bits() == x.to_bits()`（NaN を含む全ビット列）
- `biased_exponent < 2^11`、`fraction < 2^52`
- `ulp_distance(a, b) == ulp_distance(b, a)`、`ulp_distance(x, x) == Some(0)`、x の次の値との距離は 1

### 代替設計

| 案 | 採用しない理由 |
|---|---|
| 許容誤差（`abs(a−b) <= eps`）で近さを判定する | 値の大きさで ULP が変わるので、1 つの eps ではすべての範囲に合わない（1e16 付近では 1 ULP = 2） |
| 相対誤差 `abs(a−b) <= eps * max(abs(a), abs(b))` | 0 の近くで破綻する。実務では許容誤差・相対誤差・ULP を組み合わせる。ここでは原理を学ぶため ULP を実装する |
| 非正規化数の指数を「e − 1023」で計算する | e = 0 は特別扱いが必要（指数は −1022 で固定、hidden bit は 0）。分けないと 2 倍ずれる |

### 検証方法

- 既知のビット列（1.0、0.75、0.1、−0、±Inf、NaN、最小の非正規化数、最小の正規化数、最大値）の表テスト
- 擬似乱数のビット列 10 万件で往復・種類判定を標準ライブラリ（`f64::classify`）と照合
- ULP 距離: `0.1+0.2` と `0.3` が 1、`next_up` との距離が 1、境界（非正規化数と正規化数の境目、±0）
