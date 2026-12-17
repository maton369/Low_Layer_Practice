package variants

import (
	"bytes"
	"encoding/binary"
	"testing"
)

type decodeFunc func([]byte) (uint64, int, error)

var variants = map[string]decodeFunc{"base": base, "uintShift": uintShift, "checkLast": checkLast, "both": both}

// 速さの比較の前提: どの版も、成功時は encoding/binary と同じ値とバイト数を返し、失敗時は n = 0 でエラーを返す。
func TestSameResults(t *testing.T) {
	inputs := [][]byte{
		{0x00}, {0xAC, 0x02}, binary.AppendUvarint(nil, 1<<63),
		append(bytes.Repeat([]byte{0xFF}, 9), 0x01),
		append(bytes.Repeat([]byte{0xFF}, 9), 0x02),
		bytes.Repeat([]byte{0x80}, 12), {0x80},
	}
	for name, f := range variants {
		for _, in := range inputs {
			wantV, wantN := binary.Uvarint(in)
			v, n, err := f(in)
			if wantN > 0 && (err != nil || v != wantV || n != wantN) {
				t.Errorf("%s(% x) = %d, %d, %v; stdlib %d, %d", name, in, v, n, err, wantV, wantN)
			}
			if wantN <= 0 && (err == nil || n != 0) {
				t.Errorf("%s(% x) = %d, %d, %v; want error", name, in, v, n, err)
			}
		}
	}
}

// 差が最も大きく出る 10 バイトの入力で比べる。
var src10 = binary.AppendUvarint(nil, ^uint64(0))

func BenchmarkBase(b *testing.B)      { for b.Loop() { base(src10) } }
func BenchmarkUintShift(b *testing.B) { for b.Loop() { uintShift(src10) } }
func BenchmarkCheckLast(b *testing.B) { for b.Loop() { checkLast(src10) } }
func BenchmarkBoth(b *testing.B)      { for b.Loop() { both(src10) } }
func BenchmarkStdlib(b *testing.B)    { for b.Loop() { binary.Uvarint(src10) } }
