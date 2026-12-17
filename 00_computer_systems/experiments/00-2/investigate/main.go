// 00-2 Investigate: 同じ Go のプログラムが CPU アーキテクチャによって違う結果を返すかを確かめる。
// 架空の請求計算を想定: 単価 × 数量 + 調整額 を計算し、結果を整数に変換する。
//
// ビルドと実行（run.sh）:
//   arm64: そのまま実行
//   amd64: GOARCH=amd64 でビルドし、docker run --platform linux/amd64 のエミュレーションで実行
package main

import (
	"fmt"
	"math"
	"os"
	"runtime"
	"strconv"
)

//go:noinline
func charge(unitPrice, quantity, adjustment float64) float64 {
	return unitPrice*quantity + adjustment
}

//go:noinline
func chargeRounded(unitPrice, quantity, adjustment float64) float64 {
	return float64(unitPrice*quantity) + adjustment
}

//go:noinline
func toInt64(f float64) int64 { return int64(f) }

// toInt64Checked は、f が int64 で表せる範囲 [-2^63, 2^63) のときだけ変換する（修正版）。
// 上限を math.MaxInt64 と比べてはいけない: MaxInt64 (2^63-1) は float64 で表せず 2^63 に丸められるので、
// f <= math.MaxInt64 は f = 2^63 を通してしまう。2^63 と -2^63 は float64 で正確に表せる。
// NaN はどの比較も false なので、下の条件で自然に弾かれる。
//
//go:noinline
func toInt64Checked(f float64) (int64, bool) {
	const two63 = 1 << 63 // 型のない定数。float64 との比較で正確に 2^63 になる
	if f >= -two63 && f < two63 {
		return int64(f), true
	}
	return 0, false
}

//go:noinline
func naiveCheck(f float64) bool { return f >= math.MinInt64 && f <= math.MaxInt64 }

func main() {
	// 値は引数から受け取り、コンパイル時の定数畳み込みを防ぐ（run.sh が同じ値を渡す）。
	x, _ := strconv.ParseFloat(os.Args[1], 64) // 1 + 2^-30
	fmt.Printf("arch=%s\n", runtime.GOARCH)
	fmt.Printf("  charge(x, x, -1)        = %.17g  bits=%#016x\n", charge(x, x, -1), math.Float64bits(charge(x, x, -1)))
	fmt.Printf("  chargeRounded(x, x, -1) = %.17g  bits=%#016x\n", chargeRounded(x, x, -1), math.Float64bits(chargeRounded(x, x, -1)))
	big, _ := strconv.ParseFloat(os.Args[2], 64) // 1e300
	fmt.Printf("  int64(%g) = %d, int64(NaN) = %d, int64(-1.5) = %d\n", big, toInt64(big), toInt64(math.NaN()), toInt64(-1.5))
	two63 := math.Exp2(63)
	for _, f := range []float64{big, math.NaN(), two63, math.Nextafter(two63, 0), -two63} {
		v, ok := toInt64Checked(f)
		fmt.Printf("  checked(%-22.17g) = %d, %v   naive range check passes: %v\n", f, v, ok, naiveCheck(f))
	}
}
