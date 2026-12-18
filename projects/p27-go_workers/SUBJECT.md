# p27-go_workers: Go のワーカーと context

元のカリキュラムのモジュール 03 を、projects の形（仕様 → 前提の資料 → 解答を読む）に移した課題（2026-12-18 の学習者の指示。`projects/README.md`）。

**状態: 解答あり**（入門: `docs/workers_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き）。

## 目的

goroutine・チャネル・context によるキャンセルとタイムアウトで、上限のある並列のワーカーを作る。goroutine のリークを作って、見つけて、直す。

## 前提と言語

- 前提: p25（枠・背圧・止め方）
- 言語: Go（標準ライブラリだけ）

## 仕様

パッケージ `workers`（`workers.go`）:

- `Map(ctx, inputs, limit, fn) ([]R, error)`: 各入力に fn を、同時に最大 limit 個で適用し、結果を入力の順で返す。最初のエラーで残りを始めずに、そのエラーを返す。ctx が止められたら ctx.Err() を返す。どの場合も、始めた fn の終わりを待ってから返す
- `Stream(ctx, in, limit, fn) (<-chan Result[R], error)`: チャネルから来る入力を同時に最大 limit 個で処理し、結果（`Index`・`Value`・`Err`）をチャネルで返す。入力が閉じられて全部終わるか、ctx が止められたら閉じる。受け取る側がやめて ctx をキャンセルしたら、goroutine を残さない
- limit が 1 未満なら `ErrBadLimit`

## 完了条件

- `make test`（`go vet` と `go test -race`）がすべて通る
- 下の問いに答えられる

## テスト

`workers_test.go`: 結果の順番と、同時に動く数の最大がちょうど limit、最初のエラーで残りが止まる、期限切れで止まる、ctx を見ない fn でも返す前に待つ、Stream の全結果、受け取る側が途中でやめても goroutine が残らない、limit の誤り。各テストの後に、goroutine の数が元に戻ったことを確かめる。

`make validate` はスターターで失敗することを、`tests/mutants.sh` は解答にわざと誤りを入れた 4 つの版がそれぞれ失敗することを確かめる。

## 説明できるか

1. context をキャンセルしても、goroutine が終わらないのはどんなときか
2. バッファなしチャネルとバッファ付きチャネルで、送信側が止まる条件はどう違うか
3. goroutine のリークを、本番のサーバーでどう見つけるか（pprof の goroutine の一覧）
4. Map が、返す前に始めた goroutine を全部待つのはなぜか。待たないと何が起きるか
5. 最初の版の Stream のテストが、漏れを見逃したのはなぜか（`docs/workers_basics.md` 2 節）

## 発展

- 失敗した入力を、間隔を広げながら再試行する（指数バックオフ。p23 の発展）
- 入力ごとの期限（`context.WithTimeout` を fn ごとに）
- errgroup を使って Map を書き直し、違いを比べる

## 参考

- Go のドキュメント: `context`、`sync`、`runtime/pprof`
- golang.org/x/sync v0.8.0 の `errgroup/errgroup.go`、Go 1.27.5 の `runtime/chan.go`
