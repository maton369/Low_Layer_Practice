# 01-2 解説: リングバッファ、Go の channel と Rust の VecDeque、キューのメモリ保持

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 01-2、数値は `RESULTS.md` の 01-2。

---

## 1. Build: `exercises/01-2-ring/src/lib.rs`

### 追加と取り出し

```rust
// push_back
let tail = (self.head + self.len) & self.mask;   // 末尾の位置（容量 8 なら mask = 0b111）
self.slots[tail] = Some(value);
self.len += 1;

// pop_front
let v = self.slots[self.head].take();            // 枠を None に戻しながら値を取り出す
self.head = (self.head + 1) & self.mask;
self.len -= 1;
```

- `& mask` は、容量が 2 のべき乗のときだけ `% 容量` と同じ結果になる（8 = 0b1000、mask = 0b0111 で下位 3 ビットを残す。00-1 のビット演算）。
- `take()` が §3 の Investigate への対策になっている。取り出した後の枠は `None` なので、取り出した値への参照はバッファに残らない。テスト `popped_values_are_not_retained` は `Rc` の参照数で確かめている。

### 満杯のとき値を返す

`push_back` は `Result<(), T>` を返し、満杯なら渡された値を `Err(value)` で返す。値の所有権が呼び出し元に戻るので、呼び出し元は捨てる・待って再試行する・別の場所に入れるを選べる。`bool` を返す設計だと、満杯のときに値がどこに行ったかが型から分からない（Rust では値が drop される）。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | `Option<T>` の枠は、T に null に当たる表現（niche）がないとタグの分だけ大きくなる（例: `Option<u64>` は 16 バイト。00-4）。大量の小さな要素では `MaybeUninit` で枠を詰めるが、`unsafe` と Drop の実装が必要 |
| 任意 | イテレータ（先頭から順に参照する）がない。デバッグ表示やスナップショットに要る |
| 問題なし | 満杯と空の区別、折り返し、取り出した値の解放、満杯時に値を失わない、`unsafe` なし |

---

## 2. Read: Go の channel と Rust の VecDeque

### Go: `hchan`（`src/runtime/chan.go`、Go 1.27.5）

```go
type hchan struct {
	qcount   uint           // total data in the queue
	dataqsiz uint           // size of the circular queue
	buf      unsafe.Pointer // points to an array of dataqsiz elements
	...
	sendx    uint   // send index
	recvx    uint   // receive index
	recvq    waitq  // list of recv waiters
	sendq    waitq  // list of send waiters
	...
	lock mutex
}
```

- buffered channel（`make(chan T, n)`）の本体は、`buf` を先頭とする n 要素のリングバッファ。
- 満杯と空は `qcount`（要素数）で区別する。§Build の `len` と同じ方式。
- 送信は `c.sendx++` の後に `if c.sendx == c.dataqsiz { c.sendx = 0 }`（243〜245 行目）。容量は任意なのでマスクではなく比較で折り返す。
- 要素の位置は `chanbuf(c, i)` = `buf + i * elemsize`。
- リングバッファにない部分: 満杯で送信しようとした goroutine は `sendq` に、空で受信しようとした goroutine は `recvq` に並んで待つ。全体を `lock` で守る。上限のあるキューの「満杯のとき待つ」を、runtime がスケジューラと組み合わせて実装している（03 で扱う）。

### Rust: `VecDeque`（`alloc/src/collections/vec_deque/mod.rs`、Rust 1.100.1）

```rust
pub struct VecDeque<T, A: Allocator = Global> {
    // `self[0]`, if it exists, is `buf[head]`.
    // `head < buf.capacity()`, unless `buf.capacity() == 0` when `head == 0`.
    head: WrappedIndex,
    // the number of initialized elements, starting from the one at `head` and potentially wrapping around.
    len: usize,
    buf: RawVec<T, A>,
}
```

- `head` と `len` で持つ（§Build と同じ）。容量は `RawVec`（01-1 の Vec と同じ、2 倍で伸びる）で、2 のべき乗に限らない。
- 折り返しの `wrap_index` は `if logical_index >= capacity { logical_index - capacity }`（比較と引き算）。
- `push_back` は満杯なら `grow()` で伸ばす。伸ばすとき、環状に折り返している部分を新しい配列の正しい位置に移す必要がある（`handle_capacity_increase`。今回は読んでいない）。
- 枠は `RawVec` の未初期化の領域で、`Option` を使わない（§Build のレビューの `MaybeUninit` 方式）。そのぶん `unsafe` のコードが多い。

| | 01-2 の Build | Go の channel | Rust の VecDeque |
|---|---|---|---|
| 状態 | head + len | recvx + sendx + qcount | head + len |
| 折り返し | `& mask` | 比較して 0 に戻す | 比較して引く |
| 満杯のとき | 値を返す | 送信側を待たせる | 伸ばす |
| 並行アクセス | なし | mutex で守る | なし（`&mut` で排他） |

---

## 3. Investigate: キューの長さは数件なのに、メモリが解放されない

`experiments/01-2/go/retention/`。

### 症状

ジョブ（1 件 100 KiB）を slice のキューに入れて処理するワーカー。最初に 1000 件がまとめて届き、ほぼ処理し終えた時点でキューの長さは 5 件。それなのにヒープは 101.8 MiB あった（5 件なら 0.5 MiB のはず）。

### 仮説と検証

1. **処理中のジョブが参照を持ち続けている**: `pop` した値はすぐ捨てている。違う。
2. **GC がまだ動いていない**: 計測の直前に `runtime.GC()` を呼んでいる。違う。
3. **キューの底の配列が、取り出した要素を参照している**: `pop` は `s.q = s.q[1:]` で slice の先頭をずらすだけ。底の配列（1024 要素）の 0〜994 番目には、処理済みのジョブへのポインタが残っている。GC は底の配列を 1 つのオブジェクトとして全体を走査するので、slice の範囲の外でも、配列の中のポインタが指すジョブは生きていると判断する。
   - 検証: `pop` で `s.q[0] = nil` としてからずらす版では 0.7 MiB。

### いつ解放されるか

cap も出力して、定常状態（1 件届き 1 件処理）での変化を見た。

| 時点 | len | cap | ヒープ |
|---|---|---|---|
| バースト処理後 | 5 | 28 | 101.8 MiB |
| 定常 10 件後 | 5 | 18 | 102.8 MiB |
| 定常 20 件後 | 5 | 8 | 103.8 MiB |
| 定常 30 件後 | 5 | 8 | 0.9 MiB |

`q[1:]` で先頭をずらすたびに cap が 1 減り、末尾に余りがなくなった時点の append で、新しい小さな底の配列（01-1）に移った。古い 1024 要素の配列への参照がなくなり、そこから参照されていたジョブもまとめて回収された。

保持される期間は、バースト後に残った容量（ここでは 28）を使い切るまで。1 分に 1 件しか届かないシステムで 10 万件のバーストがあれば、残りの容量によっては長時間、大量のメモリを保持し続ける。

### 根本原因と修正

- 原因: slice の範囲から外れた要素も、底の配列の中にあれば GC からは生きて見える。
- 修正: 取り出した位置を nil にする（ゼロ値を書く）。または、`take()` で枠を空にするリングバッファ（§Build）か、buffered channel を使う。

### 再発防止

- 大きなオブジェクトへのポインタを持つ slice から要素を外すときは、外した位置をゼロにする。
- メモリの調査では、`len` だけでなく `cap` と底の配列の寿命を見る。ヒーププロファイル（08 の pprof）では「どこで確保されたか」は分かるが、「なぜまだ生きているか」は参照元を追う必要がある。

---

## 4. Step 8: 実務の変更を読む（Go 1.22 の `slices.Delete`、Issue #63393）

- Issue #63393「slices: have Delete and others clear the tail」（Valentin Deleplace、2023-10-05 に起票。Proposal-Accepted、マイルストーン Go1.22）
- 問題（Issue の本文）: 「If the elements have a reference type (pointer, map, slice, chan, string), or contain fields having a reference type, then (j-i) elements at the end of the original slice are left untouched and keep referencing some objects.」「They will not be garbage collected, and they may enjoy a lifetime far exceeding the intent of the developer.」「This is a memory leak.」
- 提案: `slices.Delete(a, i, j)` が、返す slice の長さの後ろの (j − i) 個をゼロにする。「zeroing the elements is error-prone, it should be taken care of by the stdlib function.」ただし、元の長さより後ろ（`s[len(s):cap(s)]`）は呼び出し元のものかもしれないので触らない。
- Go 1.22 のリリースノート: 「Functions that shrink the size of a slice (Delete, DeleteFunc, Compact, CompactFunc, and Replace) now zero the elements between the new length and the old length.」
- Go ブログ「Robust generic functions on slices」（2024-02-22）: 「These elements could contain pointers to large objects (a 20MB image), and the garbage collector would not release the memory associated with these objects.」

**§3 との対応**: §3 の `q = q[1:]` は、slice の先頭から要素を外す操作で、`slices.Delete(q, 0, 1)` と同じ問題（外した要素への参照が底の配列に残る）を持つ。Go 1.22 の変更は `slices.Delete` などの関数の中でゼロにするもので、`q[1:]` のような slice 式には効かない。自分で書いたキューでは、§3 の修正（取り出した位置を nil にする）が必要。

ここから言えること:
- 「ゼロにするのを忘れる」は、利用者に任せると繰り返し起きる誤り。標準ライブラリの関数の中で行うように変えた。
- 互換性の議論では「厳密には非互換な変更（ゼロにされた末尾を読んでいたコードの結果が変わる）だが、そのようなコードはもともと誤り」として受け入れられた（Issue のコメント。全コメントは読んでいない）。

確認した資料: https://github.com/golang/go/issues/63393、https://go.dev/doc/go1.22、https://go.dev/blog/generic-slice-functions（2026-12-17）。
