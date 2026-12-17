// 01-4 Investigate: スコアの高い順にランキングを作る。ほとんどの日は正しいが、
// ある日のランキングだけ、スコアの順に並んでいない。
//
// スコアは外部の集計から float64 で届く。集計に失敗した店舗は NaN になる（0/0 の結果）。
package main

import (
	"cmp"
	"fmt"
	"math"
	"os"
	"slices"
)

type shop struct {
	name  string
	score float64
}

func data(withNaN bool) []shop {
	scores := []float64{72, 95, 41, 88, 63, 99, 15, 54, 80, 33, 91, 27, 68, 76, 49, 85, 12, 58, 94, 37}
	shops := make([]shop, len(scores))
	for i, s := range scores {
		shops[i] = shop{fmt.Sprintf("shop%02d", i), s}
	}
	if withNaN {
		shops[7].score = math.NaN() // 集計に失敗した 1 店舗
	}
	return shops
}

// sortedDesc は、NaN を除いた残りの店舗が、スコアの大きい順に並んでいるかを返す。
// （NaN を含む隣り合う組を飛ばすだけでは、27 NaN 58 のような並びを見逃す。）
func sortedDesc(s []shop) bool {
	prev := math.Inf(1)
	for _, x := range s {
		if math.IsNaN(x.score) {
			continue
		}
		if x.score > prev {
			return false
		}
		prev = x.score
	}
	return true
}

func show(label string, s []shop) {
	fmt.Printf("%-34s sorted=%-5v", label, sortedDesc(s))
	for _, x := range s {
		fmt.Printf(" %v", x.score)
	}
	fmt.Println()
}

func main() {
	// 元のコード: 大きい順。
	byScore := func(a, b shop) int {
		if a.score > b.score {
			return -1
		}
		if a.score < b.score {
			return 1
		}
		return 0
	}
	for _, withNaN := range []bool{false, true} {
		s := data(withNaN)
		slices.SortFunc(s, byScore)
		show(fmt.Sprintf("元のコード NaN=%v", withNaN), s)
	}
	if len(os.Args) > 1 && os.Args[1] == "fixed" {
		// 修正版: cmp.Compare は NaN を他のどの値より小さいとして扱う（全順序）。大きい順なので b と a を入れ替える。
		fixed := func(a, b shop) int { return cmp.Compare(b.score, a.score) }
		s := data(true)
		slices.SortFunc(s, fixed)
		show("修正版（cmp.Compare）NaN=true", s)
	}
}
