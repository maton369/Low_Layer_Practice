# malloc を作る入門（p06-malloc を読む前に）

`malloc(42)` は、OS から受け取った大きな領域を、小さな箱に切り分けて渡す関数です。この資料は、自作の malloc（`libft_malloc.so`）の作りを、実際の出力と計測で説明します。01-7（glibc の malloc の観測、プールとアリーナ）が前提です。設計の判断は [`../DESIGN.md`](../DESIGN.md)。

## 読む順番

```
  0 docs/malloc_basics.md（この資料）
  1 src/alloc_int.h   型（ブロックのヘッダ、ゾーン、区分）   使う: なし
  2 src/zone.c        ゾーンを mmap・munmap する、番地からブロックを探す   使う: block.c
  3 src/block.c       ゾーンの中のブロックを辿る・探す・分ける・まとめる   使う: なし
  4 src/malloc.c      malloc・free・realloc・calloc（mutex 1 つ）          使う: zone.c、block.c、p01-libft
  5 src/show.c        show_alloc_mem                                     使う: zone.c、block.c
  6 DESIGN.md         設計の判断と割り切り
```

## 1. 全体の形

```
  OS（mmap）
    │ ページ単位でまとめて受け取る
    v
  ゾーン（TINY: 20480 バイト、SMALL: 135168 バイト、LARGE: 確保ごと）
    │ 中を、ヘッダ 16 バイト + 中身 のブロックに切り分ける
    v
  malloc が返す番地 = ブロックの中身の先頭（16 の倍数）
```

- 小さな確保ごとに mmap すると、1 回ごとにシステムコールとページ 1 枚（4096 バイト）が要ります。42 バイトのために 4096 バイトを使うのは無駄なので、まとめて受け取って切り分けます【環境（Linux の mmap はページ単位）】。
- 大きさで 3 つに分ける（TINY・SMALL・LARGE）のは、同じくらいの大きさを同じゾーンに集め、小さな箱の間に大きな穴ができにくくするためです（SUBJECT.md の問い 2）。

## 2. free は、どうやって大きさを知るのか（SUBJECT.md の問い 1）

`free(p)` には大きさが渡されません。そこで、`p` の **16 バイト前** にヘッダを置いておき、そこから読みます。

```
   p − 16          p                              p + 48
   +---------------+------------------------------+
   | size_flags 49 |  中身（頼まれたのは 42 バイト） |
   | used       42 |                              |
   +---------------+------------------------------+
```

`size_flags` の 49 は「中身 48 バイト + 使用中の印 1」です。中身の大きさは 16 の倍数なので、2 進数の下 4 桁は必ず 0 になり、一番下の桁が空いています。そこを印に使っています。glibc の malloc も、同じ場所に 3 つの印（7 節の `A|M|P`）を入れています。

## 3. 観測: show_alloc_mem

SUBJECT.md の例と同じ 3 つの確保（[`examples/show_demo.c`](../examples/show_demo.c)）を、自作の malloc で動かしました。

```
LARGE : 0xffffab068000
0xffffab068030 - 0xffffab0cf962 : 424242 bytes
LARGE : 0xffffab2f2000
0xffffab2f2030 - 0xffffab2f30c2 : 4242 bytes
TINY : 0xffffab2f4000
0xffffab2f4030 - 0xffffab2f405a : 42 bytes
Total : 428526 bytes
```

- 中身の先頭は、ゾーンの先頭 + 0x30（ゾーンのヘッダ 32 + ブロックのヘッダ 16 = 48）です【観測】。
- 4242 バイトは、SMALL の上限を 1024 にしたので LARGE になりました（SUBJECT.md の例の境界とは違う。境界は自分で決めてよい仕様）。
- ゾーンは番地の昇順に並んでいます。mmap は、後から頼んだ領域ほど小さい番地を返しました【観測】。

**一度つまずいたこと**: 最初はこの例が `Total : 0 bytes` になりました。最適化（`-O2`）で GCC が、番地をどこにも渡さない `malloc` と `free` の組を「何もしない」として消していたからです【観測】。番地を `volatile` の変数に入れて直しました。malloc の計測やテストを書くときの落とし穴です。

## 4. 実際のコマンドを自作の malloc で動かす

`LD_PRELOAD=libft_malloc.so` を付けると、動的ローダは、プログラムが読み込む libc より先にこのライブラリを読み込みます。`malloc` という名前は先に見つかったほうに結び付くので、プログラムの中からも、glibc の中（`strdup`・`fopen` など）からの malloc も、自作の版に来ます（p45 の 5 節）。テストでは `ls -la /usr/bin`・`sort`・`sed`・`awk` の出力が、glibc の malloc のときと一致しました。

`ls -la /usr/bin` が自分の中から呼んだ回数（`ltrace -c`。glibc の malloc で動かしたとき。ls が glibc の関数の中で間接的に呼ぶ分は数えていない）:

| 関数 | 回数 |
|---|---|
| malloc | 17932 |
| free | 15733 |
| realloc | 4632 |
| calloc | 2 |

【観測】1 回の ls で 3 万回以上です。1 回の malloc が遅いと、ふつうのコマンドが目に見えて遅くなります。

## 5. 計測と改善（Investigate）

確保と解放を混ぜて 50 万回行うプログラム（[`examples/bench.c`](../examples/bench.c)）で、glibc と比べました。

### 5.1 最初の版

| | glibc | 自作（最初の版） |
|---|---|---|
| 1 スレッド × 50 万回 | 0.01 秒 | **5.02 秒** |
| 8 スレッド × 50 万回 | 0.02 秒 | **233 秒** |

テストはすべて通っていましたが、性能の問題がありました。推測で直さず、perf（CPU がどの関数で時間を使ったかを数える道具。`lab-priv` で実行）で調べました。

```
    24.67%  zone_find_block      ← free のたびに、番地が自分のものかをブロックを先頭から辿って確かめていた
    15.24%  zone_find_fit        ← malloc のたびに、空きを先頭から探す
    12.13%  zone_coalesce        ← free のたびに、ゾーン全体を辿って空きをまとめていた
    11.19%  block_next
    10.44%  block_size@plt       ← @plt: 共有ライブラリの中の関数を、PLT（p45 の 5.4 節）を通して呼んでいた
     8.53%  block_next@plt
     5.50%  block_in_use@plt
```

### 5.2 直したこと

| 原因 | 直し方 |
|---|---|
| free がブロックを辿って番地を確かめる | 範囲・16 の倍数・使用中の印だけを確かめ、ヘッダは番地の 16 バイト前を直接読む（`zone.c`） |
| free がゾーン全体をまとめる | すぐ後ろの空きとだけまとめる。前の空きとは、malloc の探索の途中でまとめる（`block.c`） |
| ゾーンが空かを辿って調べる | ゾーンごとに使用中の数を数える（`used_blocks`） |
| 内部の関数の呼び出しが PLT を通る | `-fvisibility=hidden` でビルドし、外に見せるのは公開の 5 つだけにする（`nm -D` で 5 つだけと確かめた） |

### 5.3 直した後

| | glibc | 最初の版 | 直した後 |
|---|---|---|---|
| 1 スレッド × 50 万回 | 0.01 秒 | 5.02 秒 | **1.27 秒** |
| 8 スレッド × 50 万回 | 0.01 秒 | 233 秒 | **159 秒** |

【観測】1 スレッドで約 4 倍速くなりましたが、glibc よりまだ約 100 倍遅く、8 スレッドではほとんど変わりません。もう一度 perf で見ました。

```
（1 スレッド）
    49.05%  zone_find_fit        ← 空きを先頭から探す。残った一番の原因
    30.59%  zone_find_block      ← ゾーンの数だけ範囲を調べる
    14.61%  block_next
（2 スレッド: 9.32 秒。1 スレッドの 2 倍の仕事で約 7 倍の時間）
    49.64%  zone_find_fit
    25.87%  block_next
     4.12%  __GI___lll_lock_wait ← mutex を待っている
```

残った原因と、次の改善（今回は行わない。SUBJECT.md の「発展」）:

- **空きを先頭から探す**: 大きさの区分ごとに空きのリストを持てば、探さずに取り出せる。glibc の bins と tcache が、これにあたります（7 節）。
- **スレッドを増やすと遅くなる**: 1 つの mutex を全スレッドが取り合ううえ、各スレッドの確保がゾーンの中で混ざって並ぶので、探す距離も伸びる、と考えられます【推測】。glibc は、スレッドごとの tcache（ロックなしで使える小さな空きのリスト）と、複数の arena で避けています（SUBJECT.md の問い 5）。

## 6. 断片化（01-7 の Investigate と同じ形）

64 バイトを 20 万個確保し、64 個に 1 個だけ残して解放したときの RSS（実際に使っている物理メモリ）:

| | 確保前 | 20 万個の確保後 | 63/64 を解放した後 |
|---|---|---|---|
| glibc | 3608 KiB | 22424 KiB | 22424 KiB |
| 自作 | 1736 KiB | 18964 KiB | 18964 KiB |

【観測】どちらも、解放しても RSS は減りませんでした。自作の版では、どのゾーンにも 1 個以上が残るので、`used_blocks` が 0 にならず、どのゾーンも OS に返せません。glibc でも同じことが起きました（01-7 で観測したことと同じ）。ゾーンの中の空いたページだけを返すには、`madvise(MADV_DONTNEED)` で「このページの中身は要らない」と OS に伝える方法があります（glibc の `malloc_trim` がこれにあたる、と 01-7 で読んだ）。

## 7. 実物を読む（glibc の malloc の chunk）

この環境の glibc 2.43 の `malloc/malloc.c`（5602 行）の、chunk の説明（1083〜1170 行目付近）を読みました。取得は `scripts/fetch_oss.sh`（`labs/oss/glibc-2.43/`）。

```c
struct malloc_chunk {
  INTERNAL_SIZE_T      mchunk_prev_size;  /* Size of previous chunk (if free).  */
  INTERNAL_SIZE_T      mchunk_size;       /* Size in bytes, including overhead. */
  struct malloc_chunk* fd;         /* double links -- used only if free. */
  struct malloc_chunk* bk;
  ...
```

```
    chunk-> | Size of previous chunk, if unallocated (P clear)  |
            | Size of chunk, in bytes                     |A|M|P|
      mem-> | User data starts here...                          |
```

| | glibc の chunk | 自作のブロック |
|---|---|---|
| ヘッダ | `prev_size` と `size`（16 バイト） | `size_flags` と `used`（16 バイト） |
| 大きさの下位の印 | A（main の arena でない）・M（mmap した）・P（**前の** chunk が使用中） | 使用中（自分） |
| 前の空きとまとめる | P が 0 なら `prev_size` で前の chunk の頭が分かる（境界タグ） | できない（後ろとだけ。前は探索の途中で） |
| 空きの探し方 | 空いた chunk の中身の場所に `fd`・`bk`（同じ大きさの区分の、次と前の空き）を書いて、二重の連結リストにする | 先頭から辿る |
| 大きな確保 | 既定で 128 KiB 以上を mmap（`DEFAULT_MMAP_THRESHOLD_MIN`） | 1024 バイトを超えたら mmap |
| スレッドごとの空き | tcache（小さい区分を 64 個。`TCACHE_SMALL_BINS 64`） | なし（mutex 1 つ） |

glibc の大事な工夫は、**空いた chunk の中身（もう誰も使っていない場所）に、空きのリストの番地を書く** ことです。空きのリストのために別のメモリを用意しなくてよく、大きさの区分ごとのリストから、探さずに 1 つ取り出せます。5.3 節の残った原因（空きを先頭から探す）を解決しているのが、この仕組みです。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| ゾーン | zone / arena | mmap でまとめて受け取り、小さな箱に切り分ける領域 |
| first-fit | first fit | 先頭から探して、最初に入る空きを使う方法 |
| 断片化 | fragmentation | 空きが小さく分かれて、合計は足りるのに大きな要求に使えない状態（外部断片化）。箱の中の使わない余り（内部断片化） |
| 境界タグ | boundary tag | ブロックの終わりにも大きさを書いて、後ろのブロックから前のブロックの頭を見つけられるようにする工夫 |
| RSS | resident set size | プロセスが実際に使っている物理メモリの量 |
| tcache | thread cache | glibc の、スレッドごとの小さな空きのリスト。ロックなしで使える |
| プロファイラ | profiler | プログラムがどの関数で時間を使ったかを数える道具（perf） |
