// 00-5 Step 3: cgo で C の関数を呼ぶコストを、Go の関数呼び出しと比べる。
// 同じ処理（a + b）を、Go の関数と C の関数で 1000 万回呼ぶ。
package main

/*
static int c_add(int a, int b) { return a + b; }
*/
import "C"

import (
	"fmt"
	"time"
)

//go:noinline
func goAdd(a, b int32) int32 { return a + b }

func main() {
	const n = 10_000_000
	var s int32
	t := time.Now()
	for i := range n {
		s = goAdd(s, int32(i&1))
	}
	dGo := time.Since(t)

	var c C.int
	t = time.Now()
	for i := range n {
		c = C.c_add(c, C.int(i&1))
	}
	dC := time.Since(t)
	fmt.Printf("Go call: %5.2f ns/call  cgo call: %5.2f ns/call  ratio=%.0fx  (results %d %d)\n",
		float64(dGo.Nanoseconds())/n, float64(dC.Nanoseconds())/n,
		float64(dC)/float64(dGo), s, int32(c))
}
