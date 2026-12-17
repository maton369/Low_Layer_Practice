package wire

import (
	"bytes"
	"encoding/binary"
	"errors"
	"math"
	"testing"
)

// 境界値: 7 ビットごとの区切り（varint のバイト数が変わる点）と、型の最小値・最大値。
var boundaryU64 = []uint64{
	0, 1, 1<<7 - 1, 1 << 7, 1<<14 - 1, 1 << 14, 1<<21 - 1, 1 << 21,
	1<<56 - 1, 1 << 56, 1<<63 - 1, 1 << 63, math.MaxUint64,
}

func TestUint32BE(t *testing.T) {
	cases := []struct {
		v    uint32
		want []byte
	}{
		{0, []byte{0x00, 0x00, 0x00, 0x00}},
		{0x0A0B0C0D, []byte{0x0A, 0x0B, 0x0C, 0x0D}},
		{443, []byte{0x00, 0x00, 0x01, 0xBB}},
		{math.MaxUint32, []byte{0xFF, 0xFF, 0xFF, 0xFF}},
	}
	for _, c := range cases {
		got := AppendUint32BE(nil, c.v)
		if !bytes.Equal(got, c.want) {
			t.Errorf("AppendUint32BE(%#x) = % x, want % x", c.v, got, c.want)
		}
		back, err := Uint32BE(got)
		if err != nil || back != c.v {
			t.Errorf("Uint32BE(% x) = %#x, %v, want %#x, nil", got, back, err, c.v)
		}
	}
}

func TestAppendUint32BEKeepsPrefix(t *testing.T) {
	got := AppendUint32BE([]byte{0xEE}, 1)
	if want := []byte{0xEE, 0, 0, 0, 1}; !bytes.Equal(got, want) {
		t.Errorf("got % x, want % x", got, want)
	}
}

func TestUint32BEReadsOnlyFourBytes(t *testing.T) {
	got, err := Uint32BE([]byte{0, 0, 0, 1, 0xFF})
	if err != nil || got != 1 {
		t.Errorf("got %d, %v, want 1, nil", got, err)
	}
}

func TestUint32BEShortBuffer(t *testing.T) {
	for _, src := range [][]byte{nil, {}, {1}, {1, 2, 3}} {
		if _, err := Uint32BE(src); !errors.Is(err, ErrShortBuffer) {
			t.Errorf("Uint32BE(% x) err = %v, want ErrShortBuffer", src, err)
		}
	}
}

func TestAppendUvarintKnownVectors(t *testing.T) {
	cases := []struct {
		v    uint64
		want []byte
	}{
		{0, []byte{0x00}},
		{1, []byte{0x01}},
		{127, []byte{0x7F}},
		{128, []byte{0x80, 0x01}},
		{300, []byte{0xAC, 0x02}},
		{16384, []byte{0x80, 0x80, 0x01}},
		{math.MaxUint64, []byte{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01}},
	}
	for _, c := range cases {
		if got := AppendUvarint(nil, c.v); !bytes.Equal(got, c.want) {
			t.Errorf("AppendUvarint(%d) = % x, want % x", c.v, got, c.want)
		}
	}
}

// 標準ライブラリの出力と一致することで、形式が protobuf / Go の varint と互換であることを確かめる。
func TestAppendUvarintMatchesStdlib(t *testing.T) {
	for _, v := range boundaryU64 {
		got := AppendUvarint(nil, v)
		want := binary.AppendUvarint(nil, v)
		if !bytes.Equal(got, want) {
			t.Errorf("AppendUvarint(%d) = % x, stdlib = % x", v, got, want)
		}
	}
}

func TestUvarintRoundTrip(t *testing.T) {
	for _, v := range boundaryU64 {
		enc := AppendUvarint(nil, v)
		// 後ろに余計なバイトを付けても、varint の分だけを読むことを確かめる。
		got, n, err := Uvarint(append(enc, 0xFF, 0xFF))
		if err != nil || got != v || n != len(enc) {
			t.Errorf("Uvarint(% x ...) = %d, %d, %v, want %d, %d, nil", enc, got, n, err, v, len(enc))
		}
	}
}

func TestUvarintAcceptsNonMinimal(t *testing.T) {
	got, n, err := Uvarint([]byte{0x81, 0x00})
	if err != nil || got != 1 || n != 2 {
		t.Errorf("Uvarint(81 00) = %d, %d, %v, want 1, 2, nil", got, n, err)
	}
}

func TestUvarintErrors(t *testing.T) {
	cases := []struct {
		name string
		src  []byte
		want error
	}{
		{"empty", nil, ErrTruncated},
		{"continuation at end", []byte{0x80}, ErrTruncated},
		{"nine continuation bytes", bytes.Repeat([]byte{0x80}, 9), ErrTruncated},
		// 10 バイト目には uint64 の最上位 1 ビットしか入らない。
		{"10th byte is 2", append(bytes.Repeat([]byte{0xFF}, 9), 0x02), ErrOverflow},
		// 10 バイト目に継続ビットがあれば、後に何が来ても収まらない。入力がそこで終わっていても ErrTruncated ではない。
		{"10th byte has continuation", append(bytes.Repeat([]byte{0xFF}, 9), 0x80), ErrOverflow},
		{"11 bytes", append(bytes.Repeat([]byte{0x80}, 10), 0x01), ErrOverflow},
	}
	for _, c := range cases {
		t.Run(c.name, func(t *testing.T) {
			v, n, err := Uvarint(c.src)
			if !errors.Is(err, c.want) || n != 0 {
				t.Errorf("Uvarint(% x) = %d, %d, %v, want _, 0, %v", c.src, v, n, err, c.want)
			}
		})
	}
}

func TestZigZag(t *testing.T) {
	cases := []struct {
		v    int64
		want uint64
	}{
		{0, 0}, {-1, 1}, {1, 2}, {-2, 3}, {2, 4},
		{math.MaxInt64, math.MaxUint64 - 1},
		{math.MinInt64, math.MaxUint64},
	}
	for _, c := range cases {
		if got := ZigZagEncode(c.v); got != c.want {
			t.Errorf("ZigZagEncode(%d) = %d, want %d", c.v, got, c.want)
		}
		if got := ZigZagDecode(c.want); got != c.v {
			t.Errorf("ZigZagDecode(%d) = %d, want %d", c.want, got, c.v)
		}
	}
}

// Fuzzing: `go test -fuzz=FuzzUvarintNoPanic -fuzztime=30s`
// どんなバイト列でも panic せず、成功したときは契約（n の範囲、再エンコードした長さ）を満たすこと。
func FuzzUvarintNoPanic(f *testing.F) {
	f.Add([]byte{0xAC, 0x02})
	f.Add(bytes.Repeat([]byte{0xFF}, 11))
	f.Fuzz(func(t *testing.T, src []byte) {
		v, n, err := Uvarint(src)
		if err != nil {
			if n != 0 {
				t.Fatalf("error with n = %d", n)
			}
			return
		}
		if n < 1 || n > MaxVarintLen64 || n > len(src) {
			t.Fatalf("n = %d out of range (len(src) = %d)", n, len(src))
		}
		// 最短でない表現も受け付けるので、再エンコードは同じ長さか短くなる。
		if enc := AppendUvarint(nil, v); len(enc) > n {
			t.Fatalf("re-encoded % x is longer than input % x", enc, src[:n])
		}
	})
}

// Fuzzing: `go test -fuzz=FuzzRoundTrip -fuzztime=30s`
func FuzzRoundTrip(f *testing.F) {
	f.Add(uint64(300), int64(-1))
	f.Fuzz(func(t *testing.T, u uint64, s int64) {
		if got, _, err := Uvarint(AppendUvarint(nil, u)); err != nil || got != u {
			t.Fatalf("varint round trip %d -> %d, %v", u, got, err)
		}
		if got := ZigZagDecode(ZigZagEncode(s)); got != s {
			t.Fatalf("zigzag round trip %d -> %d", s, got)
		}
	})
}
