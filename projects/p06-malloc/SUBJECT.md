# p06-malloc: 汎用のメモリアロケータを作り、LD_PRELOAD で差し替える

42 の Advanced の malloc（42 Tokyo のパンフレットのカリキュラムマップに「malloc」の課題がある）を参考に独自に設計した課題（`docs/42_MAPPING.md`）。

## 目的

01-7 で観測した glibc の malloc（ブロックのヘッダ、大きさの区分、mmap のしきい値、断片化）と、01-7 で作ったプール・アリーナを踏まえ、どんな大きさ・寿命の確保にも使える汎用のアロケータを作る。00-5 の LD_PRELOAD で、ls や sort を自作の malloc で動かす。

## 前提と依存

- 前提: 01-7（malloc の仕組み、free list、断片化）、00-5（共有ライブラリ、シンボルの割り込み）、03 の前でも可（スレッド安全は mutex 1 つでよい）
- 依存: p01-libft の関数は使ってよい（ただし libft の中で malloc を呼ぶ関数は、自作の malloc を呼ぶことになる）

## 仕様

- `libft_malloc.so` を作る。`malloc`・`free`・`realloc`・`calloc` を標準と同じ契約で実装する（`include/ft_malloc.h`）
- 返すアドレスは 16 バイト境界。`free(NULL)` は何もしない。`calloc` は掛け算のあふれで `NULL`
- メモリは OS から `mmap` で受け取り、`munmap` で返す（`brk`・`sbrk` は使わない）
- 小さな確保（例: 128 バイト以下）と中くらいの確保（例: 1024 バイト以下）は、それぞれまとめて確保した領域（ゾーン）から切り出す。ゾーンは少なくとも 100 個の確保が入る大きさにする。大きな確保は 1 つずつ `mmap` する（境界の値は自分で決めて DESIGN に書く）
- どのスレッドから同時に呼ばれてもよい（mutex を使ってよい）
- `show_alloc_mem()`: 確保中のブロックをアドレスの昇順に、次の形式で標準出力に書く（write を使う）

```
TINY : 0x7f0000000000
0x7f0000000020 - 0x7f000000004a : 42 bytes
SMALL : 0x7f0000100000
0x7f0000100020 - 0x7f00001010b2 : 4242 bytes
LARGE : 0x7f0000200000
0x7f0000200020 - 0x7f0000267952 : 424242 bytes
Total : 428526 bytes
```

### 使える関数

`mmap`、`munmap`、`getpagesize`（または `sysconf(_SC_PAGESIZE)`）、`write`、`pthread_mutex_*`、p01-libft の関数。**標準の malloc の仲間と、内部で malloc を呼ぶ関数（printf など）は使えない**。

## 完了条件

- `make test` がすべて通る（単体のテストと、`ls`・`sort`・`sed`・`awk` を LD_PRELOAD で動かした出力の一致）
- `DESIGN.md`（この課題のディレクトリに自分で書く）に、ブロックのヘッダの形、空きの管理、ゾーンの大きさ、境界の値、スレッド安全の方法と、選んだ理由を書いている
- 下の問いに答えられる

## テスト

`tests/test_malloc.c`（LD_PRELOAD で実行）と `tests/run_tests.sh`。サニタイザは使えないので、書いた値を読み戻して壊れていないことで確かめる。

| グループ | 確かめること |
|---|---|
| preload | `malloc` のシンボルが libft_malloc.so から来ている |
| basic | 0〜10 MiB の各大きさ、16 バイト境界、`free(NULL)` |
| overlap | 2000 個の混在した確保・半分の解放と再確保で、互いの内容を壊さない |
| realloc | 伸ばしても縮めても先頭の内容を保つ、`realloc(NULL, n)` |
| calloc | 再利用されたブロックでも 0 で埋まっている、あふれで NULL |
| threads | 8 スレッドで 2 万回ずつ確保と解放を混ぜても壊れない |
| show | `show_alloc_mem` が落ちない（形式は目で確かめる） |

`make validate` は、同じテストの汎用の検査が glibc の malloc で通ることを確かめている（テスト自体の誤りの確認）。

## 説明できるか

1. `free(p)` は、p のブロックの大きさをどうやって知るか。ヘッダは何バイトで、何を持っているか
2. ゾーンを分けた（TINY・SMALL・LARGE）のはなぜか。01-7 の glibc の観測（大きな確保は mmap）と比べる
3. 隣り合う空きブロックをまとめない（coalescing しない）と、何が起きるか。テストの overlap でそれは見えるか
4. `realloc` で、その場で伸ばせるのはどんなときか。01-1 の「realloc が速かった」観測と結び付ける
5. スレッド安全のために mutex 1 つにしたら、threads のテストで何が遅くなるか。glibc の arena・tcache は何を解決しているか
6. `ls` を LD_PRELOAD で動かしたとき、自作の malloc は何回呼ばれたか（01-7・00-5 の LD_PRELOAD のカウンタで数える）

## 発展

- glibc の malloc と、同じ確保の列（ランダムな大きさ 100 万回）で時間と RSS を比べる
- 01-7 の Investigate（1/64 だけ残す）を自作の malloc で動かし、RSS が下がるかを確かめる
- `posix_memalign`・`aligned_alloc` を追加し、それを使うプログラム（例: Python）を LD_PRELOAD で動かす

## 参考

- man: `mmap(2)`、`malloc(3)`、`pthread_mutex_lock(3)`
- CS:APP 9.9、OSTEP 17。glibc の `malloc/malloc.c`（chunk の構造の説明）
