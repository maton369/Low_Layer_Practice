// 読む順番 1/1（全体の順番と前提は docs/workers_basics.md の「読む順番」）
//
//	前に読む: docs/workers_basics.md
//	次に読む: workers_test.go（約束の確かめ方）
//	このファイルが使う: context、sync（Go の標準ライブラリ）
//	このファイルを使う: workers_test.go、examples/leak
//
// Package workers は、上限のある並列実行を 2 つの形で提供する。
//
//	Map:    スライスの入力を、最大 limit 個の goroutine で処理し、結果を入力の順で返す。最初のエラーで残りを止める
//	Stream: チャネルから来る入力を、最大 limit 個の goroutine で処理し、結果をチャネルで返す。受け取る側がやめても漏れない
//
// どちらも「始めた goroutine を、返す前に全部終わらせる」。終わらせずに返すと、goroutine が残り続け（リーク）、
// メモリと、それが持つ資源（ソケットなど）を使い続ける（docs 1 節）。
package workers

import (
	"context"
	"errors"
	"sync"
)

// ErrBadLimit は、limit が 1 未満のときのエラー。
var ErrBadLimit = errors.New("workers: limit must be at least 1")

// Map は、inputs の各要素に fn を適用した結果を、inputs と同じ順で返す。同時に動く fn は最大 limit 個。
//
//   - fn がエラーを返したら、ctx から作った子の context をキャンセルして、まだ始まっていない入力を始めず、最初のエラーを返す
//   - ctx がキャンセル・期限切れになったら、同じく止めて ctx.Err() を返す
//   - どちらの場合も、もう始まった fn の終わりを待ってから返す（fn が ctx を見ずに眠り続けると、Map もそれを待つ）
//
// 例: inputs = [1, 2, 3, 4]、limit 2、fn = 2 倍にする
//
//	時刻 | 動いている fn | results
//	0    | 1、2          | [_, _, _, _]
//	1    | 3、4          | [2, 4, _, _]（1・2 が終わり、空いた 2 つの枠で 3・4 が始まる）
//	2    | なし          | [2, 4, 6, 8] を返す
func Map[T, R any](ctx context.Context, inputs []T, limit int, fn func(context.Context, T) (R, error)) ([]R, error) {
	if limit < 1 {
		return nil, ErrBadLimit
	}
	// 子の context: エラーのときに、自分たちだけを止める（呼び出し元の ctx は止めない）。
	ctx, cancel := context.WithCancel(ctx)
	defer cancel()

	results := make([]R, len(inputs))
	// 枠（セマフォ）: 容量 limit のバッファ付きチャネル。入れられたら 1 枠を取った、取り出したら返した。
	// 満杯なら、入れようとした goroutine（ここではループ）が、誰かが返すまで待つ。
	//   例: limit 2 → 1 つ目・2 つ目の送信はすぐ終わり、3 つ目は待つ
	slots := make(chan struct{}, limit)
	var wg sync.WaitGroup
	var once sync.Once
	var firstErr error

	// fail は、最初のエラーだけを覚えて、残りを止める。複数の goroutine から同時に呼ばれるので、Once で 1 回にする。
	fail := func(err error) {
		once.Do(func() {
			firstErr = err
			cancel()
		})
	}

	for i, input := range inputs {
		// 枠が空くか、止められるまで待つ。select: どちらか先に準備のできた方を選ぶ。
		select {
		case slots <- struct{}{}:
		case <-ctx.Done():
			// 止められた: 新しい入力は始めない。始めた分の終わりは、下の wg.Wait で待つ。
			fail(ctx.Err())
		}
		if ctx.Err() != nil {
			break
		}
		wg.Add(1)
		// i と input は、Go 1.22 からループの回ごとに別の変数なので、goroutine に渡しても後の回に書き換えられない
		// 【仕様（Go 1.22 のループ変数の変更）】。
		go func() {
			defer wg.Done()
			defer func() { <-slots }() // 枠を返す（fn がパニックしても返すよう defer にする）
			r, err := fn(ctx, input)
			if err != nil {
				fail(err)
				return
			}
			// 各 goroutine は results の別の添字にしか書かないので、ロックは要らない（同じ添字を 2 人が書かない）。
			results[i] = r
		}()
	}
	// 始めた goroutine を全部待つ。ここを飛ばして返すと、返した後も fn が動き続ける（リーク）。
	wg.Wait()
	if firstErr != nil {
		return nil, firstErr
	}
	// 呼び出し元の ctx が、最後の fn が終わった直後に止められていた場合も、止められたことを返す。
	if err := ctx.Err(); err != nil {
		return nil, err
	}
	return results, nil
}

// Result は、Stream の 1 つの結果。Index は入力が来た順番（0 から）。
type Result[R any] struct {
	Index int
	Value R
	Err   error
}

// Stream は、in から来る入力に fn を適用し、結果を返すチャネルに送る（終わった順。Index で元の順番が分かる）。
// 同時に動く fn は最大 limit 個。in が閉じられて全部終わるか、ctx が止められると、返すチャネルを閉じる。
//
// 受け取る側が途中で読むのをやめるときは、ctx をキャンセルしなければならない。キャンセルすれば、送り先で待っている
// goroutine も、in を読んでいる goroutine も終わる（漏れない）。キャンセルせずに読むのをやめると、送り先で永久に待つ。
//
//	in ─> [配る goroutine] ─枠─> [fn の goroutine ×limit] ─> out ─> 受け取る側
func Stream[T, R any](ctx context.Context, in <-chan T, limit int, fn func(context.Context, T) (R, error)) (<-chan Result[R], error) {
	if limit < 1 {
		return nil, ErrBadLimit
	}
	// out はバッファなし: 受け取る側が読むまで、送る側は待つ。結果を溜め込まず、受け取る速さに合わせる（背圧。p25）。
	out := make(chan Result[R])
	go func() {
		slots := make(chan struct{}, limit)
		var wg sync.WaitGroup
		// 全部の fn の goroutine が終わってから out を閉じる（閉じた後に送ると、パニックになる）。
		defer func() {
			wg.Wait()
			close(out)
		}()
		for index := 0; ; index++ {
			// 入力を受け取るか、止められるまで待つ
			var input T
			select {
			case v, ok := <-in:
				if !ok {
					return // 入力が終わった
				}
				input = v
			case <-ctx.Done():
				return
			}
			// 枠を取るか、止められるまで待つ
			select {
			case slots <- struct{}{}:
			case <-ctx.Done():
				return
			}
			wg.Add(1)
			go func() {
				defer wg.Done()
				defer func() { <-slots }()
				v, err := fn(ctx, input)
				// 結果を送るか、止められるまで待つ。ctx を見ずに out <- だけを書くと、受け取る側がやめたときに永久に待つ
				// （このパッケージの examples/leak が、その誤りの版）。
				select {
				case out <- Result[R]{Index: index, Value: v, Err: err}:
				case <-ctx.Done():
				}
			}()
		}
	}()
	return out, nil
}
