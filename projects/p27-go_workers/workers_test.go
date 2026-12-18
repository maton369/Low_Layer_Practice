package workers

// p27-go_workers のテスト。go test -race で動かす（-race: データ競合を、実行しながら見つける。Go の TSan）。

import (
	"context"
	"errors"
	"runtime"
	"sync/atomic"
	"testing"
	"time"
)

// waitGoroutines は、goroutine の数が want 以下に戻るまで、最大 2 秒待つ。戻らなければ、残っている数を返す。
// 終わった goroutine がランタイムから消えるまでには、少し時間がかかることがある。
func waitGoroutines(want int) int {
	deadline := time.Now().Add(2 * time.Second)
	for time.Now().Before(deadline) {
		if n := runtime.NumGoroutine(); n <= want {
			return n
		}
		time.Sleep(5 * time.Millisecond)
	}
	return runtime.NumGoroutine()
}

func TestMapOrderAndLimit(t *testing.T) {
	// 1000 個を limit 8 で: 結果は入力の順、同時に動く数は 8 を超えず、8 に届く
	before := runtime.NumGoroutine()
	inputs := make([]int, 1000)
	for i := range inputs {
		inputs[i] = i
	}
	var running, peak atomic.Int32
	results, err := Map(context.Background(), inputs, 8, func(ctx context.Context, x int) (int, error) {
		n := running.Add(1)
		for {
			p := peak.Load()
			if n <= p || peak.CompareAndSwap(p, n) {
				break
			}
		}
		time.Sleep(100 * time.Microsecond)
		running.Add(-1)
		return x * 2, nil
	})
	if err != nil {
		t.Fatal(err)
	}
	for i, r := range results {
		if r != i*2 {
			t.Fatalf("results[%d] = %d, want %d", i, r, i*2)
		}
	}
	if p := peak.Load(); p > 8 || p < 8 {
		t.Errorf("同時に動いた数の最大 = %d, want 8", p)
	}
	if n := waitGoroutines(before); n > before {
		t.Errorf("goroutine が残った: %d → %d", before, n)
	}
}

func TestMapFirstErrorStopsTheRest(t *testing.T) {
	// 入力 5 でエラー。残りは ctx を見て止まり、Map はそのエラーを返す。始まった fn は少ない
	before := runtime.NumGoroutine()
	boom := errors.New("boom")
	inputs := make([]int, 1000)
	for i := range inputs {
		inputs[i] = i
	}
	var started atomic.Int32
	_, err := Map(context.Background(), inputs, 4, func(ctx context.Context, x int) (int, error) {
		started.Add(1)
		if x == 5 {
			return 0, boom
		}
		select {
		case <-time.After(20 * time.Millisecond):
			return x, nil
		case <-ctx.Done():
			return 0, ctx.Err()
		}
	})
	if !errors.Is(err, boom) {
		t.Fatalf("err = %v, want boom", err)
	}
	if s := started.Load(); s > 20 {
		t.Errorf("エラーの後も始まり続けた: %d 個", s)
	}
	if n := waitGoroutines(before); n > before {
		t.Errorf("goroutine が残った: %d → %d", before, n)
	}
}

func TestMapDeadline(t *testing.T) {
	// 期限 50 ms。fn は 1 秒眠ろうとするが ctx を見ているので、Map は期限の少し後に DeadlineExceeded を返す
	before := runtime.NumGoroutine()
	ctx, cancel := context.WithTimeout(context.Background(), 50*time.Millisecond)
	defer cancel()
	start := time.Now()
	_, err := Map(ctx, make([]int, 100), 4, func(ctx context.Context, x int) (int, error) {
		select {
		case <-time.After(time.Second):
			return x, nil
		case <-ctx.Done():
			return 0, ctx.Err()
		}
	})
	elapsed := time.Since(start)
	if !errors.Is(err, context.DeadlineExceeded) {
		t.Fatalf("err = %v, want DeadlineExceeded", err)
	}
	if elapsed > 500*time.Millisecond {
		t.Errorf("期限から %v かかった", elapsed)
	}
	if n := waitGoroutines(before); n > before {
		t.Errorf("goroutine が残った: %d → %d", before, n)
	}
}

func TestMapWaitsForStartedWork(t *testing.T) {
	// ctx を見ない fn（100 ms 眠る）でも、Map は返す前にそれを待つ（返した後に fn が動いていない）
	var finished atomic.Int32
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Millisecond)
	defer cancel()
	_, err := Map(ctx, make([]int, 4), 4, func(ctx context.Context, x int) (int, error) {
		time.Sleep(100 * time.Millisecond)
		finished.Add(1)
		return x, nil
	})
	if !errors.Is(err, context.DeadlineExceeded) {
		t.Fatalf("err = %v, want DeadlineExceeded", err)
	}
	if f := finished.Load(); f != 4 {
		t.Errorf("Map が返ったとき、終わっていた fn は %d 個（4 のはず）", f)
	}
}

func TestStreamAllResults(t *testing.T) {
	// 100 個を流し、全部の結果を受け取る（終わった順だが、Index で元の順番が分かる）
	before := runtime.NumGoroutine()
	in := make(chan int)
	go func() {
		for i := 0; i < 100; i++ {
			in <- i
		}
		close(in)
	}()
	out, err := Stream(context.Background(), in, 4, func(ctx context.Context, x int) (int, error) { return x * x, nil })
	if err != nil {
		t.Fatal(err)
	}
	seen := make(map[int]int)
	for r := range out {
		seen[r.Index] = r.Value
	}
	if len(seen) != 100 || seen[7] != 49 || seen[99] != 9801 {
		t.Errorf("結果が足りない・違う: %d 個", len(seen))
	}
	if n := waitGoroutines(before); n > before {
		t.Errorf("goroutine が残った: %d → %d", before, n)
	}
}

func TestStreamConsumerStopsEarly(t *testing.T) {
	// 受け取る側が 3 つだけ読んで ctx をキャンセルする。送り先で待っていた goroutine も、配る goroutine も終わる
	before := runtime.NumGoroutine()
	ctx, cancel := context.WithCancel(context.Background())
	in := make(chan int)
	go func() {
		defer close(in)
		for i := 0; ; i++ {
			select {
			case in <- i:
			case <-ctx.Done():
				return
			}
		}
	}()
	out, err := Stream(ctx, in, 8, func(ctx context.Context, x int) (int, error) { return x, nil })
	if err != nil {
		// エラーを無視して nil のチャネルから読むと、永久に待つ（nil のチャネルの受信は、いつまでも準備ができない）
		cancel()
		t.Fatal(err)
	}
	for i := 0; i < 3; i++ {
		<-out
	}
	// キャンセルしたら、もう out を読まない（受け取る側が本当にやめた）。読み捨てると、ctx を見ずに送る誤りの版でも、
	// 送り先が詰まらずに終わってしまい、漏れを見逃す【観測（最初の版のテストは、tests/mutants.sh の誤りを見逃した）】
	cancel()
	if n := waitGoroutines(before); n > before {
		t.Errorf("goroutine が残った: %d → %d", before, n)
	}
}

func TestBadLimit(t *testing.T) {
	if _, err := Map(context.Background(), []int{1}, 0, func(ctx context.Context, x int) (int, error) { return x, nil }); !errors.Is(err, ErrBadLimit) {
		t.Errorf("Map limit 0: err = %v", err)
	}
	if _, err := Stream(context.Background(), make(chan int), 0, func(ctx context.Context, x int) (int, error) { return x, nil }); !errors.Is(err, ErrBadLimit) {
		t.Errorf("Stream limit 0: err = %v", err)
	}
}
