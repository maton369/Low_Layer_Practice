// 00-2 の主張を Go で確かめる。番号は 00-2_principles.md の節に対応する。
// 定数式は任意精度でコンパイル時に計算される（Go spec「Constant expressions」）ため、
// float64 の挙動を見たい値はすべて変数に入れてから演算する。
package main

import (
	"encoding/json"
	"fmt"
	"math"
	"math/big"
	"sort"
	"strings"
)

// bits は float64 を「符号 指数 仮数」の 2 進表記にする。
func bits(f float64) string {
	b := fmt.Sprintf("%064b", math.Float64bits(f))
	return b[:1] + " " + b[1:12] + " " + b[12:]
}

// exact は float64 に保存されている値を、丸めずに 10 進で表示する（big.Float は float64 を正確に保持できる）。
func exact(f float64) string {
	return strings.TrimRight(new(big.Float).SetFloat64(f).Text('f', 60), "0")
}

//go:noinline
func mulAdd(x, y, z float64) float64 { return x*y + z }

//go:noinline
func mulAddRounded(x, y, z float64) float64 { return float64(x*y) + z }

func main() {
	fmt.Println("== §2 ビット配置")
	for _, f := range []float64{1.0, 0.75, 0.1, math.Copysign(0, -1), math.Inf(1), math.NaN(), math.SmallestNonzeroFloat64} {
		fmt.Printf("%-24v %#016x  %s\n", f, math.Float64bits(f), bits(f))
	}

	fmt.Println("\n== §3 0.1 + 0.2")
	a, b, c := 0.1, 0.2, 0.3
	fmt.Println("a+b == c:", a+b == c, " a+b =", a+b)
	fmt.Println("保存された 0.1 :", exact(a))
	fmt.Println("保存された 0.2 :", exact(b))
	fmt.Println("保存された 0.3 :", exact(c))
	fmt.Println("a+b の結果    :", exact(a+b))
	fmt.Println("0.3 の次の値   :", exact(math.Nextafter(c, 1)), "== a+b:", math.Nextafter(c, 1) == a+b)

	fmt.Println("\n== §4 間隔と 2^53")
	p53 := math.Exp2(53)
	fmt.Println("2^53 + 1 == 2^53:", p53+1 == p53)
	fmt.Println("1 の次の値 - 1 (epsilon):", math.Nextafter(1, 2)-1, "== 2^-52:", math.Nextafter(1, 2)-1 == math.Exp2(-52))
	fmt.Println("2^53 の次の値 - 2^53:", math.Nextafter(p53, math.Inf(1))-p53)
	big1 := 1e16
	fmt.Println("1e16 + 1 == 1e16:", big1+1 == big1)
	var f32 float32 = 16777216
	fmt.Println("float32: 2^24 + 1 == 2^24:", f32+1 == f32)

	fmt.Println("\n== §5 特別な値")
	nan, zero := math.NaN(), 0.0
	negZero := math.Copysign(0, -1)
	fmt.Println("NaN == NaN:", nan == nan, " NaN != NaN:", nan != nan, " NaN < 1:", nan < 1, " NaN > 1:", nan > 1)
	fmt.Println("+0 == -0:", zero == negZero, " 1/+0:", 1/zero, " 1/-0:", 1/negZero)
	inf := math.Inf(1)
	fmt.Println("Inf - Inf:", inf-inf, " 0/0:", zero/zero)
	m := map[float64]int{}
	m[nan] = 1
	m[nan] = 2
	_, found := m[nan]
	fmt.Println("map に NaN を 2 回入れた len:", len(m), " m[NaN] は見つかる:", found)
	s := []float64{3, nan, 1, 2}
	sort.Float64s(s)
	fmt.Println("sort.Float64s:", s)
	_, err := json.Marshal(nan)
	fmt.Println("json.Marshal(NaN) err:", err)

	fmt.Println("\n== §6 結合法則")
	fmt.Println("(0.1+0.2)+0.3 =", (a+b)+c, " 0.1+(0.2+0.3) =", a+(b+c))

	fmt.Println("\n== §6 FMA")
	// x*x の正確な値は 1 + 2^-29 + 2^-60。2^-60 は 1 の近くでは 1 ULP（2^-52）より小さいので、
	// 乗算の結果を丸めると消える。FMA なら丸めずに -1 を足すので残る。
	x := 1 + math.Exp2(-30)
	fmt.Println("x*x - 1          =", mulAdd(x, x, -1))
	fmt.Println("float64(x*x) - 1 =", mulAddRounded(x, x, -1))
	fmt.Println("math.FMA(x,x,-1) =", math.FMA(x, x, -1))
	fmt.Println("2^-29            =", math.Exp2(-29))

	fmt.Println("\n== §7 整数との変換")
	hugeF, negHugeF, nanF := 1e300, -1e300, math.NaN()
	fmt.Println("int64(1e300), int64(-1e300), int64(NaN):", int64(hugeF), int64(negHugeF), int64(nanF))
	var id int64 = 1<<53 + 1
	fmt.Println("float64(2^53+1) を int64 に戻す:", int64(float64(id)), "（元は", id, "）")

	fmt.Println("\n== §9 JSON の大きな整数")
	in := []byte(`{"id": 9007199254740993}`)
	var v map[string]any
	_ = json.Unmarshal(in, &v)
	fmt.Printf("any にデコード: %T %.0f\n", v["id"], v["id"])
	dec := json.NewDecoder(strings.NewReader(string(in)))
	dec.UseNumber()
	var w map[string]any
	_ = dec.Decode(&w)
	fmt.Printf("UseNumber: %T %v\n", w["id"], w["id"])
	var typed struct{ ID int64 }
	_ = json.Unmarshal(in, &typed)
	fmt.Println("int64 のフィールドにデコード:", typed.ID)
}
