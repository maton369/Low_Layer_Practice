// 01-4 Step 3: ソート済みの配列の二分探索と map の検索を、要素数を変えて比べる。
// 二分探索は O(log n) だが、各段階の読み込みが前の比較の結果で決まり、大きな配列ではキャッシュミスになる。
package main

import (
	"fmt"
	"math/rand/v2"
	"slices"
	"time"
)

func main() {
	const lookups = 2_000_000
	for _, n := range []int{1_000, 100_000, 10_000_000} {
		keys := make([]int, n)
		for i := range keys {
			keys[i] = i * 2 // 偶数だけ（奇数は存在しないキー）
		}
		m := make(map[int]struct{}, n)
		for _, k := range keys {
			m[k] = struct{}{}
		}
		q := make([]int, lookups)
		for i := range q {
			q[i] = rand.IntN(n) * 2
		}
		var found int
		t := time.Now()
		for _, k := range q {
			if _, ok := slices.BinarySearch(keys, k); ok {
				found++
			}
		}
		bs := time.Since(t)
		t = time.Now()
		for _, k := range q {
			if _, ok := m[k]; ok {
				found++
			}
		}
		mp := time.Since(t)
		fmt.Printf("n=%9d (%6d KiB)  binary search=%6.1f ns  map=%6.1f ns  (found=%d)\n", n, n*8/1024,
			float64(bs.Nanoseconds())/lookups, float64(mp.Nanoseconds())/lookups, found)
	}
}
