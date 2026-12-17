// 予測 1〜6 のうち Go で確かめられるものをまとめて実行する。
// 定数式はコンパイル時に範囲検査されて（オーバーフローは）エラーになるため、観測したい値はすべて変数に入れてから演算する。
package main

import (
	"encoding/binary"
	"fmt"
	"math"
	"unicode/utf8"
)

func main() {
	// 予測 1
	fmt.Println("[1-1] int16 min/max:", math.MinInt16, math.MaxInt16)
	var bits uint8 = 0b1111_1110
	fmt.Println("[1-2] 1111_1110 as int8/uint8:", int8(bits), bits)
	var m1 int8 = -1
	fmt.Printf("[1-3] int16(int8(-1)) bits: %016b\n", uint16(int16(m1)))

	// 予測 2-3
	var a, b int32 = 2_000_000_000, 2_000_000_000
	fmt.Println("[2-3] int32 a + b:", a+b)

	// 予測 3-1
	var n int32 = -1
	fmt.Println("[3-1] uint32(-1), int64(-1), uint64(uint32(-1)):", uint32(n), int64(n), uint64(uint32(n)))
	fmt.Printf("      uint32(-1) in hex: %#x\n", uint32(n))

	// 予測 4
	var x int8 = -7
	fmt.Println("[4-1] -7 >> 1, -7 / 2:", x>>1, x/2)
	var u uint8 = 0b1000_0001
	fmt.Printf("[4-2] u >> 1: %08b / int8(u) >> 1: %08b (as int8: %d)\n", u>>1, uint8(int8(u)>>1), int8(u)>>1)

	// 予測 5
	buf := make([]byte, 4)
	binary.LittleEndian.PutUint32(buf, 0x0A0B0C0D)
	fmt.Printf("[5-1] LittleEndian.PutUint32(0x0A0B0C0D): % x\n", buf)
	wire := []byte{0x00, 0x00, 0x01, 0xBB}
	fmt.Println("[5-2] 00 00 01 BB as BigEndian/LittleEndian:", binary.BigEndian.Uint32(wire), binary.LittleEndian.Uint32(wire))

	// 予測 6
	s := "aé日😀"
	fmt.Println("[6-1] len, RuneCount:", len(s), utf8.RuneCountInString(s))
	fmt.Printf("      bytes: % x\n", s)
	fmt.Print("[6-2] range indices:")
	for i, r := range s {
		fmt.Printf(" %d(%c U+%04X)", i, r, r)
	}
	fmt.Println()
	j := "日本"
	fmt.Println("[6-3] Go s[:2] Println:", j[:2])
	fmt.Printf("      s[:2] as %%q: %q / bytes: % x / valid UTF-8: %v\n", j[:2], j[:2], utf8.ValidString(j[:2]))
}
