# スレッドプールの入門（p25-thread_pool、03）

スレッドプールは、決まった数のスレッドを先に作っておき、仕事の列から 1 つずつ取り出して実行させる仕組みです。Web サーバーの要求の処理、データベースの接続の処理、Node.js（libuv）のファイル I/O など、多くの実務のソフトウェアの中にあります。この課題では、上限のある列・条件変数・2 種類の止め方を持つプールを、C の 1 ファイル（約 190 行）で作りました。

結果（2026-12-18）:

- `make test`: ASan・UBSan の版と、TSan の版（clang）の両方で 11/11 でした（3 回続けて）。
- `make validate`: OK。
- `make helgrind`: 報告なし。
- `tests/mutants.sh`: わざと誤りを入れた 6 つの版は、どれも失敗しました。

## 読む順番

```
  0 docs/pool_basics.md（この資料）
  1 前提: p10 の docs/philo_basics.md（mutex・futex・TSan）、p23（self-pipe で防いだ「見てから眠る」の競合）
  2 include/thread_pool.h（約束と状態の図）→ src/thread_pool.c
  3 tests/test_pool.c → tests/mutants.sh → examples/bench.c → examples/run_observe.sh
```

## 1. なぜプールか

【観測】小さな仕事 2 万個を処理する時間（`examples/bench.c`、3 回）:

| 方法 | 1 回目 | 2 回目 | 3 回目 |
|---|---|---|---|
| 仕事ごとにスレッドを作って join する | 936 ms | 1029 ms | 1155 ms |
| 4 つのワーカーのプールに入れる | 15 ms | 14 ms | 14 ms |

スレッドを 1 つ作るには、スタックのメモリの確保（mmap）、`clone` のシステムコール、終わったときの片付けが要ります。仕事そのものより、ずっと高くつきます。プールは、その費用を最初の 1 回だけにします。

## 2. 条件変数: 「条件が成り立つまで眠る」

ワーカーは、列が空なら眠り、仕事が入ったら起きます。投入する人は、列が満杯なら眠り、空きができたら起きます。どちらも「条件を見る → 成り立たなければ眠る」ですが、mutex を持ったまま眠ると、誰も列を触れません。mutex を放してから眠ると、放した直後・眠る直前に条件が変わり、起こしてもらえないまま眠り続けることがあります（p23 で self-pipe が防いだのと同じ競合）。

条件変数の `pthread_cond_wait(&cond, &lock)` は、**mutex を放すことと眠ることを、不可分に行います**。起きたときは、mutex を取り直してから戻ります。

```c
pthread_mutex_lock(&pool->lock);
while (pool->count == 0 && pool->state == RUNNING)      // if ではなく while
  pthread_cond_wait(&pool->not_empty, &pool->lock);
```

### while で囲む理由

起こされても、条件が成り立っているとは限りません。

1. 1 つの仕事に 2 人のワーカーが起こされ、もう 1 人が先に取ってしまった
2. 理由なく起きることがある（spurious wakeup）【仕様（pthread_cond_wait(3)）】

起きるたびに条件を見直します。【観測】`tests/mutants.sh` で `while` を `if` にすると、テストが止まりました（時間切れ）。空の列から取り出してしまい、列の数が壊れたと考えられます【推測（どの瞬間に壊れたかは見ていない）】。

### signal と broadcast

- 仕事を 1 つ入れたら `signal`（1 人だけ起こす）。全員を起こすと、1 人以外は条件を見て、また眠るだけです。
- 止めるときは `broadcast`（全員を起こす）。眠っている全員が、止まったことを知る必要があります。【観測】止めるときを `signal` にすると、眠ったままのワーカーが残り、join が終わらずにテストが止まりました。

## 3. 上限のある列と背圧

列に上限がないと、投入が処理より速いとき、列が伸び続けてメモリを使い果たします。上限があれば、満杯のときに投入する人が待たされ、投入の速さが処理の速さに合わせられます。これが **背圧**（back pressure）です。

【観測】1 つのワーカー（仕事ごとに約 1 µs 遅い）に、20 万個の仕事（それぞれ 1 KiB の荷物を持つ）を速く投入しました。

| 列の上限 | 最大の RSS | かかった時間 |
|---|---|---|
| 16 | 3 MiB | 18477 ms |
| 2,000,000（上限なしと同じ） | 205 MiB | 18343 ms |

- 全体の時間は同じでした。処理の速さが同じなので、終わるまでの時間は変わりません。
- 上限がないと、まだ処理されていない荷物が全部メモリに溜まりました（20 万 × 1 KiB ≒ 200 MiB）。本番のサーバーでこれが起きると、メモリが足りなくなって OOM で殺されます（p11 の cgroup の memory.max）。
- 満杯のときに待つのではなく、すぐに断る方法もあります（この課題の `pool_try_submit`。HTTP の 503 で「今は受けられない」と返すのと同じ考え方）。

## 4. 止め方: 残った仕事をどうするか

| 止め方 | 新しい投入 | 列に残った仕事 | 実行中の仕事 |
|---|---|---|---|
| `pool_shutdown` | 断る（−1） | 全部実行する | 終わりを待つ |
| `pool_shutdown_now` | 断る（−1） | 捨てる（数を返す） | 終わりを待つ |

- 満杯で待っている投入する人も、止められたら −1 で戻らなければなりません。待っている間に止められたかを、起きた後に見直します。【観測】`tests/mutants.sh` でこの見直しを消すと、止めた後の投入が成功してしまいました。
- 実行中の仕事は、途中で止めません。C のスレッドを外から安全に止める方法はないからです（`pthread_cancel` は、ロックを持ったまま止まる危険があります）。Java の `ExecutorService` の `shutdown`・`shutdownNow` も、同じ 2 つの止め方を持っています【推測（Java のコードは読んでいない）】。

### futex の回数

【観測】2 万個の仕事で、futex のシステムコールは 13566 回（仕事 1 つあたり約 0.7 回）、うち 2707 回がエラーでした（`strace -f -c`）。条件変数の待ちと起こしは、p10 で読んだ futex でできています。エラーは、futex_wait で眠ろうとした瞬間に値がもう変わっていた（EAGAIN）分と考えられます【推測（エラーの種類は数えていない）】。取り合いがなく、眠る必要がなかった仕事では、システムコールは起きません。

## 5. 道具の確認で分かったこと（TSan と BTI）

【観測】gcc 15 の TSan でビルドしたテストは、何も書かずに SIGILL で止まりました。gdb で見ると、止まった命令は glibc 2.43 の `__sigsetjmp` の先頭の `bti c` でした。`sigsetjmp` を呼ぶだけの小さなプログラムでも、gcc の TSan 付きでは同じく止まり、TSan なしでは動きました。

```
=> 0xffffafc68298 <__GI___sigsetjmp>:	bti	c
```

- BTI（Branch Target Identification）は、間接分岐で飛んでよい場所に印（`bti`）を付け、印と合わない分岐を CPU が止める、arm64 の仕組みです。この CPU は対応していました（`/proc/cpuinfo` の `bti`）。
- TSan は `pthread_cond_wait` を横取りし、その中で `sigsetjmp` を使います。gcc の TSan の、glibc の `__sigsetjmp` への分岐の仕方が、`bti c`（関数の呼び出しで来てよい）と合わないと考えられます【推測（TSan のアセンブリは読んでいない）】。p10 では TSan が動いたのは、条件変数を使っていなかったからです。
- glibc の調整の項目 `glibc.cpu.aarch64_bti` は、もともと 0 で、変えても止まりました。
- clang 21 の TSan では起きなかったので、TSan の版は clang でビルドしています（`Makefile` のコメント）。

道具が、環境によって動かないことがあります。そのときは、道具の問題と自分のコードの問題を分けるために、**一番小さな再現**（`sigsetjmp` を呼ぶだけ）を作ってから判断します。

### TSan が見つけるのは「実際に起きた」競合だけ

【観測】最初のテストは、「try_submit が満杯かを、mutex を取らずに見る」誤りを見逃しました。TSan は、2 つのスレッドが順番の決まりなく、実際に同時に同じ値を触ったときだけ報告します。最初のテストでは、メインのスレッドが atomic の変数で仕事の開始を待ってから try_submit を呼んでいたので、TSan から見ると順番が決まっていました。4 つのスレッドから try_submit を同時に何万回も呼ぶテストを足すと、TSan がデータ競合を報告しました。

## 6. 実物を読む: libuv のスレッドプール

libuv（Node.js の土台）1.48.0 の `src/threadpool.c`（418 行。`labs/oss/libuv-1.48.0/`。SHA-256 の先頭は 29e60a2409e78b8d）。ファイル I/O や DNS の問い合わせなど、OS に非同期の版がない仕事を、このプールで実行します【推測（libuv の全体は読んでいない）】。

ワーカー:

```c
  uv_mutex_lock(&mutex);
  for (;;) {
    /* `mutex` should always be locked at this point. */

    /* Keep waiting while either no work is present or only slow I/O
       and we're at the threshold for that. */
    while (uv__queue_empty(&wq) ||
           (uv__queue_head(&wq) == &run_slow_work_message &&
            uv__queue_next(&run_slow_work_message) == &wq &&
            slow_io_work_running >= slow_work_thread_threshold())) {
      idle_threads += 1;
      uv_cond_wait(&cond, &mutex);
      idle_threads -= 1;
    }

    q = uv__queue_head(&wq);
    if (q == &exit_message) {
      uv_cond_signal(&cond);
      uv_mutex_unlock(&mutex);
      break;
    }
```

投入:

```c
  uv__queue_insert_tail(&wq, q);
  if (idle_threads > 0)
    uv_cond_signal(&cond);
  uv_mutex_unlock(&mutex);
```

| | この課題 | libuv |
|---|---|---|
| 列 | 上限のある輪の配列。満杯なら投入する人が待つ | 上限のない連結リスト。投入は待たない（背圧なし） |
| 待つ条件 | `while` で囲む | `while` で囲む（遅い I/O の上限の条件も含む） |
| 起こす | 入れるたびに `signal` | 眠っているワーカー（`idle_threads`）がいるときだけ `signal` |
| 止める | 状態を変えて `broadcast` | 特別な「終わり」の目印（`exit_message`）を列に入れる。見たワーカーは、次のワーカーを `signal` してから終わる（目印が順に伝わる） |
| スレッドの数 | 引数 | 既定 4。環境変数 `UV_THREADPOOL_SIZE`（最大 1024） |

- `idle_threads` を数えるのは、眠っている人がいないときの `signal`（futex のシステムコール）を省くためと考えられます【推測】。
- 遅いファイル I/O の仕事は、使えるスレッドの数に上限（`slow_work_thread_threshold`）を設けています。全部のスレッドが遅い I/O で埋まり、速い仕事が待たされるのを防いでいると考えられます【推測（関数の中身は読んでいない）】。
- 背圧がないのは、libuv を使う側（Node.js のプログラム）が、投入の速さを自分で決める作りだからと考えられます【推測】。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| スレッドプール | thread pool | 先に作ったスレッドで、仕事の列を処理する仕組み |
| 条件変数 | condition variable | mutex を放して眠り、起こされたら取り直す道具 |
| spurious wakeup | spurious wakeup | 条件変数の wait が、起こされていないのに戻ること |
| 背圧 | back pressure | 処理が追いつかないとき、投入する側を待たせる（または断る）こと |
| BTI | Branch Target Identification | 間接分岐で飛んでよい場所を、印で決める arm64 の仕組み |
| Helgrind | Helgrind | Valgrind の道具。ロックの使い方の誤りとデータ競合を見つける |
