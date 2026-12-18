# p25-thread_pool: スレッドプール

元のカリキュラムのモジュール 03 を、projects の形（仕様 → 前提の資料 → 解答を読む）に移した課題（2026-12-18 の学習者の指示。`projects/README.md`）。

**状態: 解答あり**（入門: `docs/pool_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き）。

## 目的

決まった数のスレッドで仕事の列を処理する。mutex と条件変数、上限のある列（満杯なら投入する側が待つ＝背圧）、2 種類の止め方を、TSan と Helgrind でデータ競合がないことを確かめながら組み立てる。

## 前提と言語

- 前提: p10（mutex・futex・TSan）、p23（「見てから眠る」の競合）
- 言語: C（C の標準ライブラリと pthread だけ）

## 仕様

`include/thread_pool.h` の約束（変更しない）:

| 関数 | 約束 |
|---|---|
| `pool_create(threads, capacity)` | ワーカー threads 個、列の上限 capacity。1 未満・失敗で NULL |
| `pool_submit(pool, fn, arg)` | 列に入れる。満杯なら空くまで待つ。成功 0、止められていれば −1。fn はちょうど 1 回実行される |
| `pool_try_submit(pool, fn, arg)` | 満杯なら待たずに 1。止められていれば −1 |
| `pool_shutdown(pool)` | 新しい投入を断り、列に残った仕事を全部実行してから、ワーカーを全部待つ |
| `pool_shutdown_now(pool)` | 新しい投入を断り、まだ始まっていない仕事を捨て（数を返す）、実行中の仕事を待つ |
| `pool_destroy(pool)` | 止められていなければ shutdown してから、メモリを返す |

満杯で待っている投入する人は、止められたら −1 で戻る。destroy の後、スレッドは残らない。

## 完了条件

- `make test` がすべて通る（ASan・UBSan と TSan の 2 回）
- 下の問いに答えられる

## テスト

`tests/test_pool.c`（11 項目）。10 万個の仕事の合計、1 万個の仕事がちょうど 1 回ずつ、満杯で投入する人が待つ（3 つで止まり、開けると 5 つ全部）、try_submit が満杯で 1、4 つのスレッドから同時に try_submit（受け付けた数 = 実行された数）、shutdown は列の 50 個を実行、shutdown_now は 10 個を捨てる、止めた後の投入は −1、待っている投入する人は止めると −1、引数の誤り、スレッドが残らない。

`make helgrind`（任意）は Helgrind で確かめる。`make validate` はスターターで失敗することを、`tests/mutants.sh` は解答にわざと誤りを入れた 6 つの版がそれぞれ失敗することを確かめる。

## 説明できるか

1. 条件変数の wait を if ではなく while で囲むのはなぜか（spurious wakeup と、起こされた人が複数いる場合）
2. 列に上限がないと、投入が処理より速いときに何が起きるか（`docs/pool_basics.md` 3 節の観測）
3. 仕事を 1 つ入れたら signal、止めるときは broadcast なのはなぜか
4. 仕事を、mutex を持ったまま実行してはいけないのはなぜか
5. TSan が、データ競合のあるコードでも報告しないことがあるのはなぜか（5 節）
6. libuv のプールは、止めるときに全員を broadcast で起こさず、どう止めているか

## 発展

- 仕事の結果を受け取る（future・promise。終わるまで待つ関数）
- 仕事の優先度（列を 2 つ持つ、ヒープにする）
- ワーカーの数を、列の長さに合わせて増減する

## 参考

- man: `pthread_cond_wait(3)`、`pthread_cond_signal(3)`
- libuv 1.48.0 の `src/threadpool.c`
