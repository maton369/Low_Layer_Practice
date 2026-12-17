// 01-1 Step 3: append で容量（cap）がどう増えるかを観測する。
// 増えるたびに「古い cap → 新しい cap（倍率）」を出す。要素の大きさで丸め方が変わるので 2 種類の型で見る。
package main

import "fmt"

func trace[T any](name string, n int) {
	var s []T
	prev := cap(s)
	fmt.Printf("== %s\n", name)
	for i := 0; i < n; i++ {
		var zero T
		s = append(s, zero)
		if c := cap(s); c != prev {
			if prev > 0 {
				fmt.Printf("  %6d -> %6d  (x%.2f)\n", prev, c, float64(c)/float64(prev))
			} else {
				fmt.Printf("  %6d -> %6d\n", prev, c)
			}
			prev = c
		}
	}
}

func main() {
	trace[int64]("[]int64（8 バイト）", 5000)
	trace[[3]int64]("[][3]int64（24 バイト）", 2000)
}
