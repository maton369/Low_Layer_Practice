// 01-3 Investigate: ユーザー ID ごとの件数を数える集計処理。ある取引先のデータだけ、
// 同じ件数なのに処理が数百倍遅い。
//
// 集計には、自作の開番地法（線形探索）のハッシュ表を使っている（標準の map より速いという理由で導入された想定）。
package main

import (
	"fmt"
	"math/rand/v2"
	"os"
	"time"
)

// counter は uint64 のキーごとの件数を数える。容量は 2 のべき乗、使用率が 1/2 を超えたら 2 倍にする。
// slot.used == false が空き。削除はない。
type counter struct {
	slots   []slot
	used    int
	hash    func(uint64) uint64
	probes  int // 統計: 探索で調べた枠の合計
	lookups int
}

type slot struct {
	key   uint64
	count int
	used  bool
}

func newCounter(hash func(uint64) uint64) *counter {
	return &counter{slots: make([]slot, 16), hash: hash}
}

func (c *counter) add(key uint64) {
	if (c.used+1)*2 > len(c.slots) {
		c.grow()
	}
	mask := uint64(len(c.slots) - 1)
	i := c.hash(key) & mask
	c.lookups++
	for {
		c.probes++
		s := &c.slots[i]
		if !s.used {
			*s = slot{key: key, count: 1, used: true}
			c.used++
			return
		}
		if s.key == key {
			s.count++
			return
		}
		i = (i + 1) & mask
	}
}

func (c *counter) grow() {
	old := c.slots
	c.slots = make([]slot, len(old)*2)
	c.used = 0
	for _, s := range old {
		if s.used {
			for range s.count {
				c.add(s.key)
			}
		}
	}
}

// identity は、キーをそのままハッシュ値にする（元のコード）。
func identity(k uint64) uint64 { return k }

// fibonacci は 2^64 / 黄金比 に近い奇数を掛けて、上位ビットを下位に混ぜる（修正版）。
// 掛け算で下位ビットの差が上位ビットに伝わり、xor-shift で上位ビットを表の添字に使う下位ビットに戻す。
func fibonacci(k uint64) uint64 {
	h := k * 0x9E3779B97F4A7C15
	return h ^ (h >> 32)
}

func run(name string, ids []uint64, hash func(uint64) uint64) {
	c := newCounter(hash)
	t := time.Now()
	for _, id := range ids {
		c.add(id)
	}
	d := time.Since(t)
	fmt.Printf("  %-28s %8.1f ms  平均探索長 %8.1f\n", name, float64(d.Microseconds())/1000,
		float64(c.probes)/float64(c.lookups))
}

func main() {
	const n = 50_000
	seq := make([]uint64, n)    // 取引先 A: 連番の ID
	random := make([]uint64, n) // 取引先 B: ランダムな ID
	stride := make([]uint64, n) // 取引先 C: シャード番号を下位ビットに持つ ID（4096 刻み）
	for i := range n {
		seq[i] = uint64(i)
		random[i] = rand.Uint64()
		stride[i] = uint64(i) << 12
	}
	hashes := []struct {
		name string
		f    func(uint64) uint64
	}{{"identity", identity}}
	if len(os.Args) > 1 && os.Args[1] == "fixed" {
		hashes = append(hashes, struct {
			name string
			f    func(uint64) uint64
		}{"fibonacci", fibonacci})
	}
	for _, h := range hashes {
		fmt.Printf("== hash=%s（各 %d 件）\n", h.name, n)
		run("取引先 A（連番）", seq, h.f)
		run("取引先 B（ランダム）", random, h.f)
		run("取引先 C（4096 刻み）", stride, h.f)
	}
	// 比較: 標準の map
	t := time.Now()
	m := map[uint64]int{}
	for _, id := range stride {
		m[id]++
	}
	fmt.Printf("== 標準の map: 取引先 C %.1f ms\n", float64(time.Since(t).Microseconds())/1000)
}
