// 01-3 Step 3: Go の map の反復順序。同じ map を 3 回反復し、先頭の 8 個のキーを表示する。
package main

import "fmt"

func main() {
	m := make(map[int]bool)
	for i := range 100 {
		m[i] = true
	}
	for round := range 3 {
		var first []int
		for k := range m {
			if len(first) == 8 {
				break
			}
			first = append(first, k)
		}
		fmt.Printf("round %d: %v\n", round, first)
	}
}
