// 01-5 Investigate: 注文 ID から注文を引くメモリ上の索引。開発環境（ランダムなテスト ID）では速かったのに、
// 本番（採番された連番の ID）ではデータが増えるほど登録と検索が遅くなる。
//
// 索引は、範囲検索（ID の範囲で注文を列挙）のために、map ではなく二分探索木で実装されている。
package main

import (
	"fmt"
	"math/rand/v2"
	"os"
	"time"
)

type order struct{ id uint64 }

// ---- 元のコード: 平衡化しない二分探索木 ----

type node struct {
	key         uint64
	val         *order
	left, right *node
}

type bst struct{ root *node }

func (t *bst) insert(k uint64, v *order) {
	p := &t.root
	for *p != nil {
		if k < (*p).key {
			p = &(*p).left
		} else if k > (*p).key {
			p = &(*p).right
		} else {
			(*p).val = v
			return
		}
	}
	*p = &node{key: k, val: v}
}

func (t *bst) get(k uint64) *order {
	n := t.root
	for n != nil {
		switch {
		case k < n.key:
			n = n.left
		case k > n.key:
			n = n.right
		default:
			return n.val
		}
	}
	return nil
}

func height(n *node) int {
	h := 0
	stack := []struct {
		n *node
		d int
	}{{n, 1}}
	for len(stack) > 0 { // 再帰すると、連番の木では深さ n の再帰になるので明示的なスタックで数える
		top := stack[len(stack)-1]
		stack = stack[:len(stack)-1]
		if top.n == nil {
			continue
		}
		h = max(h, top.d)
		stack = append(stack, struct {
			n *node
			d int
		}{top.n.left, top.d + 1}, struct {
			n *node
			d int
		}{top.n.right, top.d + 1})
	}
	return h
}

// ---- 修正版: treap（各ノードに乱数の優先度を持たせ、優先度についてはヒープ条件を保つ） ----
// キーの順序では二分探索木、優先度ではヒープ。挿入の順序に関係なく、木の形は乱数の優先度だけで決まるので、
// 期待される高さは O(log n)。回転は AVL と同じ操作。

type tnode struct {
	key         uint64
	prio        uint64
	val         *order
	left, right *tnode
}

type treap struct{ root *tnode }

func rotRight(n *tnode) *tnode { l := n.left; n.left = l.right; l.right = n; return l }
func rotLeft(n *tnode) *tnode  { r := n.right; n.right = r.left; r.left = n; return r }

func tinsert(n *tnode, k uint64, v *order) *tnode {
	if n == nil {
		return &tnode{key: k, prio: rand.Uint64(), val: v}
	}
	switch {
	case k < n.key:
		n.left = tinsert(n.left, k, v)
		if n.left.prio > n.prio {
			n = rotRight(n)
		}
	case k > n.key:
		n.right = tinsert(n.right, k, v)
		if n.right.prio > n.prio {
			n = rotLeft(n)
		}
	default:
		n.val = v
	}
	return n
}

func (t *treap) insert(k uint64, v *order) { t.root = tinsert(t.root, k, v) }
func (t *treap) get(k uint64) *order {
	n := t.root
	for n != nil {
		switch {
		case k < n.key:
			n = n.left
		case k > n.key:
			n = n.right
		default:
			return n.val
		}
	}
	return nil
}

func theight(n *tnode) int {
	if n == nil {
		return 0
	}
	return 1 + max(theight(n.left), theight(n.right))
}

type index interface {
	insert(uint64, *order)
	get(uint64) *order
}

func run(name string, idx index, ids []uint64, h func() int) {
	t := time.Now()
	for _, id := range ids {
		idx.insert(id, &order{id})
	}
	ins := time.Since(t)
	t = time.Now()
	for _, id := range ids {
		if idx.get(id) == nil {
			panic("missing")
		}
	}
	get := time.Since(t)
	n := float64(len(ids))
	fmt.Printf("  %-22s n=%6d  登録 %8.1f ns/件  検索 %8.1f ns/件  高さ %6d\n", name, len(ids),
		float64(ins.Nanoseconds())/n, float64(get.Nanoseconds())/n, h())
}

func main() {
	for _, n := range []int{1_000, 10_000, 40_000} {
		seq := make([]uint64, n)
		rnd := make([]uint64, n)
		for i := range n {
			seq[i] = uint64(i + 1)
			rnd[i] = rand.Uint64()
		}
		fmt.Printf("== n=%d\n", n)
		b1 := &bst{}
		run("BST、ランダムな ID", b1, rnd, func() int { return height(b1.root) })
		b2 := &bst{}
		run("BST、連番の ID", b2, seq, func() int { return height(b2.root) })
		if len(os.Args) > 1 && os.Args[1] == "fixed" {
			t1 := &treap{}
			run("treap、連番の ID", t1, seq, func() int { return theight(t1.root) })
		}
	}
}
