// 00-3 Step 3: Go の内部 ABI（ABIInternal）で、引数と戻り値がどのレジスタに入るかを観測する。
// go build -gcflags=-S で、C と同じ形の関数のアセンブリを比べる。
package main

import "fmt"

//go:noinline
func add3(a, b, c int) int { return a + b + c }

//go:noinline
func callee(x int) int { return x * 3 }

//go:noinline
func caller(x int) int {
	r := callee(x)
	return r + x
}

// 複数の戻り値: C は 1 つしか返せないが、Go はレジスタで複数返す。
//
//go:noinline
func divmod(a, b int) (int, int) { return a / b, a % b }

func main() {
	q, r := divmod(17, 5)
	fmt.Println(add3(1, 2, 3), caller(5), q, r)
}
