// 00-2 Step 8: Go Issue #81589（compress/flate の出力が CPU アーキテクチャで変わる）を手元で再現できるか試す。
// 決定的に生成したデータを各圧縮レベルで圧縮し、出力の SHA-256 を表示する。arm64 と amd64 で比べる。
package main

import (
	"bytes"
	"compress/flate"
	"crypto/sha256"
	"encoding/binary"
	"fmt"
	"math"
	"runtime"
)

// data は、単語を擬似乱数で並べたテキスト（圧縮しやすいが単純すぎないデータ）を作る。
// 同じ seed なら、どの環境でも同じバイト列になる（整数演算だけを使う）。
func data(n int) []byte {
	words := []string{"low", "layer", "float", "fused", "multiply", "add", "round", "bits", "go", "arm64", "amd64", "\n"}
	var b bytes.Buffer
	s := uint64(0x9E3779B97F4A7C15)
	for b.Len() < n {
		s ^= s << 13
		s ^= s >> 7
		s ^= s << 17
		b.WriteString(words[s%uint64(len(words))])
		if s>>60 != 0 {
			b.WriteByte(' ')
		} else {
			fmt.Fprintf(&b, "%d", s>>40)
		}
	}
	return b.Bytes()
}

// mFastLog2 は Go 1.27.5 の src/compress/flate/token.go 189〜197 行目のコピー（BSD-3-Clause、Copyright The Go Authors）。
// 非公開関数なので、アーキテクチャごとの出力を直接比べるためにコピーした。195 行目の乗算と加算が FMA にまとめられうる。
//
//go:noinline
func mFastLog2(val float32) float32 {
	ux := int32(math.Float32bits(val))
	log2 := (float32)(((ux >> 23) & 255) - 128)
	ux &= -0x7f800001
	ux += 127 << 23
	uval := math.Float32frombits(uint32(ux))
	log2 += ((-0.34484843)*uval+2.02466578)*uval - 0.67487759
	return log2
}

func main() {
	// mFastLog2 を 1〜10^6 の入力で計算し、出力のビット列全体のハッシュを表示する。
	h := sha256.New()
	var buf [4]byte
	for i := 1; i <= 1_000_000; i++ {
		binary.LittleEndian.PutUint32(buf[:], math.Float32bits(mFastLog2(float32(i))))
		h.Write(buf[:])
	}
	fmt.Printf("arch=%s mFastLog2(1..1e6) sha256=%x\n", runtime.GOARCH, h.Sum(nil))

	in := data(1 << 20)
	fmt.Printf("arch=%s input=%x\n", runtime.GOARCH, sha256.Sum256(in))
	for level := flate.BestSpeed; level <= flate.BestCompression; level++ {
		var out bytes.Buffer
		w, _ := flate.NewWriter(&out, level)
		w.Write(in)
		w.Close()
		fmt.Printf("  level %d: %7d bytes sha256=%x\n", level, out.Len(), sha256.Sum256(out.Bytes()))
	}
}
