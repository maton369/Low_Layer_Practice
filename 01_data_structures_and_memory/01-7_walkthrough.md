# 01-7 解説: プールとアリーナ、Go の runtime の割り当て、解放しても RSS が下がらない問題

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 01-7、数値は `RESULTS.md` の 01-7。

---

## 1. Build: `exercises/01-7-pool/alloc.c`

### プール（固定長の free list）

```
チャンク（malloc した大きな領域）:
[ ヘッダ 16B: 次のチャンク ][ 枠 0 ][ 枠 1 ][ 枠 2 ] ...
                              ↓ 空き枠の先頭 8 バイトに「次の空き枠」を書く
free_list → 枠 0 → 枠 1 → 枠 2 → ... → NULL
```

- 確保は free list の先頭を外すだけ、解放は先頭に戻すだけ（どちらも O(1)。01-2 の連結リストのスタック）。
- 空き枠の中身は使われていないので、そこに次の空き枠へのポインタを書く。管理用の別の領域が要らない（intrusive list、01-2）。
- 直前に解放した枠を次に返す（LIFO）。その枠はキャッシュに残っている可能性が高い。

### ASan の毒（poison）

```c
void pool_free(struct pool *p, void *x) {
  *(void **)x = p->free_list;
  p->free_list = x;
  POISON(x, p->slot_size);        // ASAN_POISON_MEMORY_REGION
}
void *pool_alloc(struct pool *p) {
  void *slot = p->free_list;
  UNPOISON(slot, p->slot_size);   // 次のポインタを読む前に毒を外す
  p->free_list = *(void **)slot;
  ...
}
```

自作のアロケータでは、ASan は「malloc で確保した 1 つの大きなチャンク」しか知らず、その中の枠を解放しても気づかない。手動で毒を付けると、解放した枠への読み書きを `use-after-poison` として検出できる（`uaf.c` で確認）。ASan なしのビルドでは、マクロが何もしない。

チャンクを `free` に返す前に毒を外している（`pool_destroy`）。外さずに返すと、同じ領域を後で malloc が再利用したときに誤検出になりうる（ASan の手動の毒の扱いの一般的な注意。ASan のドキュメントでは確かめていない）。

### アリーナ

```c
uintptr_t aligned = (cur + align - 1) & ~(uintptr_t)(align - 1);   // 次の align の倍数に切り上げ
if (足りない) { 新しいブロックを malloc（要求がブロックより大きければ専用の大きさ） }
a->cur = (char *)(aligned + size);
return (void *)aligned;
```

切り上げの式は 00-1 のビット演算（align が 2 のべき乗のときだけ正しいので、先に検査する）。`arena_reset` は全ブロックを解放するだけで、個々の確保を辿らない。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | `pool_free` は、このプールのポインタか、二重解放でないかを検査しない（未定義動作）。デバッグ版では、枠ごとの使用中フラグで検査できる。ASan 付きなら、二重解放は毒の付いた領域への書き込みとして検出される（未確認） |
| 改善すべき | アリーナの未使用部分に毒を付けていない。アリーナで確保した領域からはみ出した読み書きは検出されない |
| 任意 | プールは一度確保したチャンクを `pool_destroy` まで返さない。ピーク時の量のメモリを持ち続ける |
| 問題なし | 大きさの計算のあふれの検査、16 バイト境界、LIFO の再利用、ASan の毒で解放後の使用を検出 |

---

## 2. Read: Go の runtime のメモリ割り当て（`src/runtime/malloc.go`、Go 1.27.5）

### 設計の要約（先頭コメント）

- 「This was originally based on tcmalloc, but has diverged quite a bit.」
- 「Small allocation sizes (up to and including 32 kB) are rounded to one of about 70 size classes, each of which has its own free set of objects of exactly that size.」区分ごとのプール（§Build の考え方を約 70 個並べたもの）。
- 割り当ての階層:
  1. P（論理プロセッサ）ごとの `mcache` から、区分に合う `mspan`（同じ区分の枠が並んだページの塊）の空き枠を探す。「This can all be done without acquiring a lock.」
  2. 空きがなければ、区分ごとの `mcentral` から空きのある `mspan` をもらう（ロックが要るが、span ごとにまとめてもらうのでロックの回数が減る）
  3. それもなければ `mheap` からページをもらう
  4. それもなければ OS から 1 MB 以上をまとめてもらう
- 32 KB を超える大きな確保は `mheap` から直接。

01-3 の Swiss Table の「1 回の操作の上限」と同じく、ここでも「よく通る道はロックなし・O(1)、まれな道だけ重い処理」という階層になっている。

### 大きさの区分（`src/internal/runtime/gc/sizeclasses.go`）

```
// class  bytes/obj  bytes/span  objects  tail waste  max waste  min align
//    48       6528       32768        5         128      6.23%        128
//    49       6784       40960        6         256      4.36%        128
//    50       6912       49152        7         768      3.37%        256
```

01-1 で観測した `[]int64` の 512 → 848 は、式の 832 要素 × 8 = 6656 バイトを区分 49（6784 バイト）に切り上げ、6784 / 8 = 848 要素になった結果。01-1 では推測にとどめていたが、ここで確かめた。区分 49 では、1 つの span（40960 バイト = 5 ページ）に 6 個の枠を置き、256 バイトが余る（tail waste）。

---

## 3. Investigate: バッチの大半を解放したのに、メモリ（RSS）が下がらない

`experiments/01-7/c/fragment.c`。

### 症状

200 万件 × 100 バイトのレコードを処理するバッチ。処理後に 64 件に 1 件（約 3 MiB）だけを残して残りを解放したが、RSS は 231 MiB から 215 MiB にしか下がらなかった。

### 仮説と検証

1. **解放し忘れ**: 解放した件数を数えると、残すもの以外はすべて free している。違う。
2. **malloc が OS にメモリを返していない**: glibc の malloc は、解放したブロックを自分の free list に置いて再利用に備える。OS に返すのは、ヒープの末尾が空いたとき（brk で縮める）と、`malloc_trim` を呼んだとき。
   - `malloc_trim(0)` を呼ぶと 124 MiB まで下がった。下がったが、残す 3 MiB よりはるかに大きい。
3. **なぜ 124 MiB 残るか**: 1 件は 112 バイト（`malloc(100)` の間隔、予測 1）なので、4 KiB のページに約 36 件が並ぶ。64 件に 1 件を残すと、およそ 2 ページに 1 ページは残すレコードを含む。使用中のブロックを 1 つでも含むページは OS に返せない（外部断片化）。

### 最初の修正の失敗

「残すレコードを新しく確保して複製し、バッチのレコードは全部解放する」に直したが、RSS は 219 MiB で下がらなかった。

複製を確保した時点ではバッチのレコードがまだ使用中なので、複製はヒープの末尾（バッチの後ろ）に置かれた。その後バッチを全部解放しても、ヒープの末尾に複製（使用中）があるので、brk でヒープを縮められない。途中の空きは free list に戻っただけ。

複製の考え方自体は正しく、「バッチを解放してから複製」の順にすればヒープを縮められる可能性がある。ただし、解放してから複製するには、残すデータを別の場所に退避する必要がある。

### 修正

バッチのレコードを、malloc ではなくバッチ専用のアリーナ（`mmap` で受け取った 200 MB の領域）から切り出した。処理の最後に、残すものを malloc で複製し、アリーナを `munmap` で丸ごと OS に返す。RSS は 6 MiB になった。

### 根本原因と再発防止

- 原因: 寿命の違うデータ（バッチの間だけ要るものと、その後も残すもの）を、同じヒープに混ぜて置いた。
- 寿命がそろったデータ（バッチ・リクエスト単位）は、まとめて捨てられる領域（アリーナ）に置く。残すものは別の場所に移す。
- 監視では RSS だけでなく、アロケータの統計（glibc の `malloc_stats`・`mallinfo2`、Go の `runtime.MemStats`）を見て、「使用中」と「確保したが空き」を区別する。
- 長く動くサーバーで断片化が問題になるなら、jemalloc などのアロケータへの差し替えも候補（効果は計測で確かめる）。

---

## 4. Step 8: 実務の提案を読む（Go のアリーナの提案、Issue #51317）

Issue #51317「proposal: arena: new package providing memory arenas」（Dan Scales、2022-02-22 に起票。ラベル Proposal-Hold）

- 動機: 「large Go applications spend a significant amount of CPU time doing garbage collection. In addition, the average heap size is often significantly larger than necessary, in order to reduce the frequency at which the garbage collector needs to run.」
- 効果: 「We have implemented arenas at Google, and have shown savings of up to 15% in CPU and memory usage for a number of large applications, mainly due to reduction in garbage collection CPU time and heap memory usage.」
- API の案:

```go
func New() *Arena
func (a *Arena) Free()   // "Applications must not call any method on this arena after it has been freed."
func (a *Arena) New(objPtr interface{})
func (a *Arena) NewSlice(slicePtr interface{}, cap int)
```

- 安全性: unsafe なアリーナならさらに 5〜10% 速いが「we feel very strongly that arenas in Go need to be safe.」（解放後にアリーナのオブジェクトを使うと、メモリ破壊ではなく確実に異常終了するようにする）
- 現状（Issue の冒頭の注記、2023-01-17）: 「This proposal is on hold indefinitely due to serious API concerns. The GOEXPERIMENT=arena code may be changed incompatibly or removed at any time, and we do not recommend its use in production.」

**01-7 との対応**:
- 動機は Investigate と同じ「寿命がそろったデータをまとめて捨てたい」。GC のある言語では、それが GC の CPU 時間とヒープの大きさの削減として表れる。
- C のアリーナ（Build・Investigate）は解放後の使用を検査しない。Go の提案は、そこを安全にする（解放後の使用を検出して止める）ことにこだわった。
- 保留の理由は「API の懸念」。アリーナを使う関数は引数にアリーナを受け取る必要があり、その要求が呼び出し元・ライブラリの API に広がる（具体的な議論は、Issue のコメントの大半を読めなかったので確かめていない）。

ここから言えること: 「速くなる」（最大 15%）ことが実測で示されても、言語やライブラリの API の分かりやすさ・安全性を優先して取り入れないことがある。性能の改善は、保守と安全性とのトレードオフで決まる。

確認した資料: https://github.com/golang/go/issues/51317（冒頭の本文と最初のコメントのみ。2026-12-17）。Go 1.20 のリリースノートにはアリーナの記述がなかった。
