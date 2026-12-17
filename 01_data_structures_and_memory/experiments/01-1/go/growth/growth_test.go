package main

import "testing"

// 1 万要素を append するとき、容量を先に確保するかどうかで、割り当て回数と時間がどう変わるか。
const n = 10_000

var sink []int64

func BenchmarkAppendNoPrealloc(b *testing.B) {
	for b.Loop() {
		var s []int64
		for i := range n {
			s = append(s, int64(i))
		}
		sink = s
	}
}

func BenchmarkAppendPrealloc(b *testing.B) {
	for b.Loop() {
		s := make([]int64, 0, n)
		for i := range n {
			s = append(s, int64(i))
		}
		sink = s
	}
}
