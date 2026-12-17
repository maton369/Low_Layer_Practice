// 00-4 Investigate: goroutine ごとに別々のカウンタを増やしているだけなのに、
// goroutine を増やすと 1 回あたりが遅くなる。
//
// 各 goroutine は自分専用のカウンタ（counters[w]）だけを書き、他と共有する変数はない。
// ロックも使っていない。layout を切り替えて、配列の要素の間隔だけを変える。
package main

import (
	"flag"
	"fmt"
	"runtime"
	"sync"
	"sync/atomic"
	"time"
	"unsafe"
)

const iters = 20_000_000

// 間隔 8 バイト: 隣の goroutine のカウンタが同じキャッシュラインに入る。
type plain struct{ n atomic.Int64 }

// 間隔 64 バイト。
type pad64 struct {
	n atomic.Int64
	_ [64 - 8]byte
}

// 間隔 128 バイト（Go の internal/cpu.CacheLinePadSize と同じ）。
type pad128 struct {
	n atomic.Int64
	_ [128 - 8]byte
}

// run は workers 個の goroutine に、それぞれ counters[w] を iters 回増やさせ、経過時間を返す。
func run[T any](workers int, inc func(*T)) time.Duration {
	counters := make([]T, workers)
	var wg sync.WaitGroup
	start := time.Now()
	for w := range workers {
		wg.Go(func() {
			c := &counters[w]
			for range iters {
				inc(c)
			}
		})
	}
	wg.Wait()
	return time.Since(start)
}

// pair は 2 つの goroutine に、128 バイト境界にそろえた領域の offA と offB の位置のカウンタを
// 増やさせる。間隔 64 のときに「同じ 128 バイト区画の中」か「区画をまたぐ」かを区別するため。
func pair(offA, offB uintptr) time.Duration {
	raw := make([]byte, 512+128)
	base := uintptr(unsafe.Pointer(&raw[0]))
	skip := (128 - base%128) % 128
	// raw はこの関数の終わりまで生きているので、内部を指すポインタは有効。
	a := (*atomic.Int64)(unsafe.Pointer(&raw[skip+offA]))
	b := (*atomic.Int64)(unsafe.Pointer(&raw[skip+offB]))
	var wg sync.WaitGroup
	start := time.Now()
	for _, c := range []*atomic.Int64{a, b} {
		wg.Go(func() {
			for range iters {
				c.Add(1)
			}
		})
	}
	wg.Wait()
	return time.Since(start)
}

func main() {
	maxW := flag.Int("max", runtime.NumCPU(), "最大の goroutine 数")
	flag.Parse()
	for _, o := range [][2]uintptr{{0, 8}, {0, 64}, {64, 128}, {0, 128}, {0, 256}} {
		fmt.Printf("pair offsets %3d,%3d: %7.1f ms\n", o[0], o[1], ms(pair(o[0], o[1])))
	}
	fmt.Printf("GOMAXPROCS=%d, 1 goroutine あたり %d 回の atomic.Add\n", runtime.GOMAXPROCS(0), iters)
	fmt.Printf("要素の大きさ: plain=%d pad64=%d pad128=%d\n",
		unsafe.Sizeof(plain{}), unsafe.Sizeof(pad64{}), unsafe.Sizeof(pad128{}))
	for w := 1; w <= *maxW; w *= 2 {
		p := run(w, func(c *plain) { c.n.Add(1) })
		q := run(w, func(c *pad64) { c.n.Add(1) })
		r := run(w, func(c *pad128) { c.n.Add(1) })
		fmt.Printf("workers=%2d  plain=%7.1f ms  pad64=%7.1f ms  pad128=%7.1f ms\n",
			w, ms(p), ms(q), ms(r))
	}
}

func ms(d time.Duration) float64 { return float64(d.Microseconds()) / 1000 }
