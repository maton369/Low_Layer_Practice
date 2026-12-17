package smallmap

import (
	"fmt"
	"testing"
)

// 01-3 Step 3: 要素数が少ないとき、map と slice の線形探索のどちらが速いか。
// キーは string（実務の設定名やヘッダ名を想定）。存在するキーを順に引く。

func keys(n int) []string {
	ks := make([]string, n)
	for i := range ks {
		ks[i] = fmt.Sprintf("header-name-%03d", i)
	}
	return ks
}

var sink int

func BenchmarkLookup(b *testing.B) {
	for _, n := range []int{4, 8, 16, 64, 256} {
		ks := keys(n)
		m := make(map[string]int, n)
		for i, k := range ks {
			m[k] = i
		}
		b.Run(fmt.Sprintf("map/n=%d", n), func(b *testing.B) {
			i := 0
			for b.Loop() {
				sink += m[ks[i%n]]
				i++
			}
		})
		b.Run(fmt.Sprintf("slice/n=%d", n), func(b *testing.B) {
			i := 0
			for b.Loop() {
				want := ks[i%n]
				for j, k := range ks {
					if k == want {
						sink += j
						break
					}
				}
				i++
			}
		})
	}
}
