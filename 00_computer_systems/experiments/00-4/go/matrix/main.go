// 00-4 Step 3: 同じ行列の合計を、行の順と列の順で読んだときの時間を比べる。
// 行列は 1 本の []int32 に行優先（row-major）で置く。行の順なら連続したアドレスを読み、
// 列の順なら n*4 バイトおきに読む。
package main

import (
	"fmt"
	"time"
)

func main() {
	for _, n := range []int{256, 1024, 4096} {
		a := make([]int32, n*n)
		for i := range a {
			a[i] = int32(i & 7)
		}
		best := func(f func() int64) (time.Duration, int64) {
			var d time.Duration = 1 << 62
			var s int64
			for range 3 {
				t := time.Now()
				s = f()
				if e := time.Since(t); e < d {
					d = e
				}
			}
			return d, s
		}
		row, s1 := best(func() int64 {
			var s int64
			for i := 0; i < n; i++ {
				for j := 0; j < n; j++ {
					s += int64(a[i*n+j])
				}
			}
			return s
		})
		col, s2 := best(func() int64 {
			var s int64
			for j := 0; j < n; j++ {
				for i := 0; i < n; i++ {
					s += int64(a[i*n+j])
				}
			}
			return s
		})
		perElem := func(d time.Duration) float64 { return float64(d.Nanoseconds()) / float64(n*n) }
		fmt.Printf("n=%4d (%6d KiB)  row=%5.2f ns/elem  col=%5.2f ns/elem  col/row=%5.1fx  (sum equal=%v)\n",
			n, n*n*4/1024, perElem(row), perElem(col), float64(col)/float64(row), s1 == s2)
	}
}
