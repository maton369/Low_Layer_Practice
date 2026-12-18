# Go のワーカーと context の入門（p27-go_workers、03）

p25 で C で作ったスレッドプールと同じことを、Go の goroutine・チャネル・context で作ります。Go では「並列に動かす」こと自体はとても簡単で（`go f()`）、**難しいのは止めること** です。止め損ねた goroutine は、誰にも気づかれずに残り続けます（goroutine のリーク）。

結果（2026-12-18）:

- `make test`（`go vet` と `go test -race`）: 3 回続けて通りました。
- `make validate`: OK。
- `tests/mutants.sh`: わざと誤りを入れた 4 つの版は、どれも失敗しました。

## 読む順番

```
  0 docs/workers_basics.md（この資料）
  1 前提: p25 の docs/pool_basics.md（枠・背圧・止め方）、p10（データ競合）
  2 workers.go（Map と Stream）→ workers_test.go
  3 tests/mutants.sh → examples/leak/main.go → examples/run_observe.sh
```

## 1. goroutine のリーク

goroutine は、関数から戻るまで残ります。チャネルの送信や受信で、誰も相手をしてくれないまま待つと、永久に戻りません。**goroutine はガベージコレクションされません**。

【観測】1000 個の goroutine が、結果をバッファなしのチャネルに送り、受け取る側は最初の 1 つだけを受け取って戻りました（`examples/leak`）。

```
始め         goroutine の数: 1
buffered   goroutine の数: 1       ← 容量 1000 のチャネルなら、送信は待たずに終わる
leak       goroutine の数: 1000    ← バッファなしなら、999 個が送信で待ち続ける
--- pprof の goroutine の一覧（先頭）
goroutine profile: total 1000
999 @ 0x881d8 0x21214 0x20e28 0xdc8d0 0x8e014
#	0xdc8cf	main.firstResult.func1+0x3f	/work/projects/p27-go_workers/examples/leak/main.go:27
```

- `pprof` の goroutine の一覧は、同じ場所で止まっている goroutine をまとめて、数と場所を示します。「999 個が `main.go:27`（チャネルへの送信）で止まっている」と分かります。本番のサーバーでは、`net/http/pprof` を有効にして `/debug/pprof/goroutine?debug=1` を見ます。数が時間とともに増え続けていれば、リークです。
- 【観測】眠っている goroutine 10 万個で、スタックは 195 MiB 増えました（1 個あたり約 2 KiB）。OS のスレッド（p26 で見た既定のスタックは 8 MiB）よりずっと軽いですが、ゼロではありません。漏れ続ければ、いつか OOM で殺されます。

### バッファなしとバッファ付き: 送信が止まる条件

| チャネル | 送信が待つとき |
|---|---|
| バッファなし（`make(chan T)`） | 受け取る人が来るまで、いつも待つ（受け渡しが同時に起きる） |
| バッファ付き（`make(chan T, n)`） | バッファが満杯（n 個たまっている）のときだけ待つ |

バッファを大きくすれば漏れは消えますが、それは「全部の結果を受け取る人がいなくても、送る側が終われる」ようにしただけです。数が決まっていない場合は、次の context を使います。

## 2. context: 止める知らせを配る

`context.Context` は、「もうやめてよい」という知らせ（`ctx.Done()` が閉じる）を、関数の呼び出しの木に沿って配る仕組みです。

- `context.WithCancel`: `cancel()` を呼ぶと、その ctx と、そこから作った子の ctx の全部の `Done()` が閉じます。
- `context.WithTimeout`: 時間が来たら、自動で `cancel` されます。

**context は、止めてくれるわけではありません**。各 goroutine が `ctx.Done()` を見て、自分で戻る必要があります。

```go
select {
case out <- result:        // 受け取ってもらえた
case <-ctx.Done():         // もうやめてよい（受け取る人はいない）
}
```

- ctx を見ずに `out <- result` とだけ書くと、受け取る側がやめたときに永久に待ちます。【観測】`tests/mutants.sh` で `Stream` をこう書き換えると、「受け取る側が途中でやめる」テストで goroutine が残り、失敗しました。
- ctx を見ない処理（`time.Sleep`、ctx を受け取らないライブラリの呼び出し）は、キャンセルしても止まりません。`Map` は、そういう処理でも、返す前に終わりを待ちます（テストの `TestMapWaitsForStartedWork`）。

### テストが漏れを見逃した理由

【観測】最初の `TestStreamConsumerStopsEarly` は、ctx をキャンセルした後で `for range out {}` と残りを読み捨てていました。その結果、ctx を見ずに送る誤りの版でも、送り先が詰まらずに終わり、テストが通ってしまいました。「受け取る側が本当にやめた」状態（キャンセルしたら、もう読まない）を作って、初めて漏れが見えました。**漏れのテストは、漏れが起きる状況を正確に作らないと、通ってしまいます**。

## 3. この課題の 2 つの形

| | `Map` | `Stream` |
|---|---|---|
| 入力 | スライス（数が決まっている） | チャネル（いつ終わるか分からない） |
| 結果 | 入力の順のスライス | 終わった順にチャネルへ（`Index` で元の順番） |
| 同時に動く数 | 枠（容量 limit のバッファ付きチャネル） | 同じ |
| 最初のエラー | 子の ctx を cancel して、残りを始めない | 結果の `Err` に入れて、受け取る側に任せる |
| 終わり方 | 始めた goroutine を `wg.Wait()` で全部待ってから返す | 全部終わってから out を閉じる |

**枠（セマフォ）としてのバッファ付きチャネル**: 容量 limit のチャネルに入れたら 1 枠を取り、取り出したら返します。満杯なら、入れようとした側が待ちます。p25 の C の「満杯なら not_full で待つ」を、チャネル 1 本で書けます。

【観測】`tests/mutants.sh` で次の誤りを入れると、それぞれ失敗しました。

- 枠を limit の 2 倍にする → 同時に動く数の最大が 16 になった
- 最初のエラーで残りを止めない → 1000 個全部を始め、時間がかかった
- `wg.Wait()` を消す → 返した後も goroutine が `results` に書き込み、`-race` がデータ競合を報告した

## 4. 実物を読む

### errgroup（golang.org/x/sync）

`errgroup/errgroup.go`（v0.8.0、135 行。`labs/oss/x-sync-0.8.0/`）。Go で「いくつかの処理を並列に動かし、最初のエラーで全体を止める」ときの定番です。

```go
func (g *Group) Go(f func() error) {
	if g.sem != nil {
		g.sem <- token{}
	}

	g.wg.Add(1)
	go func() {
		defer g.done()

		if err := f(); err != nil {
			g.errOnce.Do(func() {
				g.err = err
				if g.cancel != nil {
					g.cancel(g.err)
				}
			})
		}
	}()
}
```

```go
func (g *Group) SetLimit(n int) {
	...
	g.sem = make(chan token, n)
}
```

- `SetLimit` の枠は、この課題と同じ容量 n のバッファ付きチャネル（`g.sem`）です。
- 最初のエラーだけを `sync.Once`（`errOnce`）で覚えて、`WithContext` で作った ctx を cancel します。この課題の `fail` と同じ形です。
- `Wait` は `wg.Wait()` で全部を待ってから、最初のエラーを返します。

### Go のランタイム: チャネルの送信で眠るところ

Go 1.27.5 の `runtime/chan.go`（コンテナの `$(go env GOROOT)/src` にあります）の `chansend`。受け取る人がいないバッファなしのチャネルに送るとき:

```go
	// Block on the channel. Some receiver will complete our operation for us.
	gp := getg()
	mysg := acquireSudog()
	...
	mysg.g = gp
	...
	c.sendq.enqueue(mysg)
	...
	gopark(chanparkcommit, unsafe.Pointer(&c.lock), reason, traceBlockChanSend, 2)
```

- 送る goroutine（`gp`）を、チャネルの送り待ちの列（`sendq`）に入れて、`gopark` で眠らせます。OS のスレッドを眠らせるのではなく、Go のスケジューラーがこの goroutine を外し、同じ OS のスレッドで別の goroutine を動かします（p10 の futex で眠るのとは違う層）。
- 受け取る人が来ると、`sendq` から取り出して起こします。受け取る人が来なければ、列に残ったままです。1 節のリークの 999 個は、この列で眠っていました。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| goroutine | goroutine | Go のランタイムが管理する軽いスレッド。OS のスレッドの上で切り替えて動かす |
| goroutine のリーク | goroutine leak | 終わらない goroutine が残り続けること |
| context | context | キャンセルと期限を、呼び出しの木に沿って配る仕組み |
| セマフォ | semaphore | 同時に使える数を限る仕組み。Go ではバッファ付きチャネルで書ける |
| errgroup | errgroup | 並列の処理を待ち、最初のエラーで全体を止める、golang.org/x/sync のパッケージ |
| gopark | gopark | Go のランタイムで、goroutine を眠らせてスケジューラーに戻る関数 |
