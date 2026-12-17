// 01-1 Investigate: 木の根から葉までの経路をすべて集める。小さな木では正しいが、
// 深い木では、集めた経路の一部が別の経路に書き換わる。
package main

import (
	"fmt"
	"os"
	"slices"
)

type node struct {
	val         int
	left, right *node
}

// allPaths は根から各葉までの値の列を、左から順に返す。
func allPaths(root *node) [][]int {
	var res [][]int
	var walk func(n *node, path []int)
	walk = func(n *node, path []int) {
		if n == nil {
			return
		}
		path = append(path, n.val)
		if n.left == nil && n.right == nil {
			res = append(res, path)
			return
		}
		walk(n.left, path)
		walk(n.right, path)
	}
	walk(root, nil)
	return res
}

// complete は深さ depth の完全二分木を作る（値は幅優先の番号）。
func complete(depth int) *node {
	var build func(i, d int) *node
	build = func(i, d int) *node {
		if d == 0 {
			return nil
		}
		return &node{val: i, left: build(2*i, d-1), right: build(2*i+1, d-1)}
	}
	return build(1, depth)
}

// valid は、各経路が「親の番号 = 子の番号 / 2」を満たし、葉が左から順に並んでいるかを確かめる。
func valid(paths [][]int) bool {
	for k, p := range paths {
		for i := 1; i < len(p); i++ {
			if p[i]/2 != p[i-1] {
				return false
			}
		}
		if k > 0 && paths[k-1][len(paths[k-1])-1] >= p[len(p)-1] {
			return false
		}
	}
	return true
}

func main() {
	for depth := 1; depth <= 8; depth++ {
		paths := allPaths(complete(depth))
		fmt.Printf("depth=%d paths=%d valid=%v\n", depth, len(paths), valid(paths))
		if depth == 4 {
			for _, p := range paths {
				fmt.Printf("  %v (len=%d cap=%d &p[0]=%p)\n", p, len(p), cap(p), &p[0])
			}
		}
	}
	if len(os.Args) > 1 && os.Args[1] == "fixed" {
		fmt.Println("-- fixed")
		for depth := 1; depth <= 8; depth++ {
			paths := allPathsFixed(complete(depth))
			fmt.Printf("depth=%d paths=%d valid=%v\n", depth, len(paths), valid(paths))
		}
	}
}

// allPathsFixed は保存するときに複製する。path の配列は再帰の中で使い回すので、
// res に入れるのは独立したコピーにする。
func allPathsFixed(root *node) [][]int {
	var res [][]int
	var walk func(n *node, path []int)
	walk = func(n *node, path []int) {
		if n == nil {
			return
		}
		path = append(path, n.val)
		if n.left == nil && n.right == nil {
			res = append(res, slices.Clone(path))
			return
		}
		walk(n.left, path)
		walk(n.right, path)
	}
	walk(root, nil)
	return res
}
