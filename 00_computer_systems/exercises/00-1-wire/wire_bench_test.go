package wire

import (
	"encoding/binary"
	"fmt"
	"math"
	"testing"
)

// Step 7 の計測。実行: go test -run='^$' -bench=. -benchmem -count=10 | tee bench.txt; benchstat bench.txt
// b.Loop（Go 1.24 以降）は、ループ本体の関数呼び出しの引数と戻り値を生かしたままにするので、
// コンパイラが呼び出しを消してしまう（計測対象が実行されない）ことを防げる。

// varint のバイト数ごとの代表値。7 ビット × (バイト数 − 1) で 1 バイト増える。
var varintSizes = []struct {
	name string
	v    uint64
}{
	{"1B", 1},
	{"2B", 300},
	{"5B", math.MaxUint32},
	{"10B", math.MaxUint64},
}

func BenchmarkUint32BE(b *testing.B) {
	src := AppendUint32BE(nil, 0x0A0B0C0D)
	for b.Loop() {
		Uint32BE(src)
	}
}

func BenchmarkUvarint(b *testing.B) {
	for _, s := range varintSizes {
		src := AppendUvarint(nil, s.v)
		b.Run(fmt.Sprintf("wire/%s", s.name), func(b *testing.B) {
			for b.Loop() {
				Uvarint(src)
			}
		})
		b.Run(fmt.Sprintf("stdlib/%s", s.name), func(b *testing.B) {
			for b.Loop() {
				binary.Uvarint(src)
			}
		})
	}
}

// Append 形式の利点の確認: 毎回 nil に追記すると毎回スライスを確保するが、
// 使い回すバッファ（buf[:0]）に追記すると、容量が足りる限り確保しない。
func BenchmarkAppendUvarint(b *testing.B) {
	b.Run("nil-dst", func(b *testing.B) {
		for b.Loop() {
			AppendUvarint(nil, 300)
		}
	})
	b.Run("reused-dst", func(b *testing.B) {
		buf := make([]byte, 0, MaxVarintLen64)
		for b.Loop() {
			buf = AppendUvarint(buf[:0], 300)
		}
	})
}
