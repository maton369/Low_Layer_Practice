// ZigZag の 2 つの書き方が、arm64 でどんな機械語になるかを比べる（00-1 の読解の補足）。
//   go build -gcflags=-S . 2>&1 | grep -A8 STEXT   # -S: コンパイラが生成したアセンブリを表示する
package zz

//go:noinline
func zigzagShift(v int64) uint64 { return uint64(v<<1) ^ uint64(v>>63) }

// encoding/binary.AppendVarint と同じ書き方（分岐あり）。
//
//go:noinline
func zigzagBranch(x int64) uint64 {
	ux := uint64(x) << 1
	if x < 0 {
		ux = ^ux
	}
	return ux
}
