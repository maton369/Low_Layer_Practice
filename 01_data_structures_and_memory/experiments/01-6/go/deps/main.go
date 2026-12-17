// 01-6 Investigate: パッケージの依存関係に循環がないかを検査するツール。小さなプロジェクトでは正しいが、
// あるプロジェクトでは「循環依存がある」と報告される。実際に依存を辿っても循環は見つからない。
package main

import (
	"fmt"
	"os"
	"strings"
)

type graph map[string][]string

// hasCycleBuggy は元のコード。深さ優先探索で、一度訪れたパッケージにもう一度着いたら循環と判断する。
func hasCycleBuggy(g graph, root string) (bool, []string) {
	visited := map[string]bool{}
	var path []string
	var dfs func(n string) bool
	dfs = func(n string) bool {
		if visited[n] {
			path = append(path, n)
			return true
		}
		visited[n] = true
		path = append(path, n)
		for _, d := range g[n] {
			if dfs(d) {
				return true
			}
		}
		path = path[:len(path)-1]
		return false
	}
	return dfs(root), path
}

// hasCycle は修正版。各パッケージを 3 つの状態で区別する（三色の深さ優先探索）:
// white（未訪問）、gray（探索中: 今の経路の上にある）、black（探索済み: その先に循環はない）。
// 循環は「gray のパッケージにもう一度着いた」ときだけ。black に着いたのは、別の経路から合流しただけ。
func hasCycle(g graph, root string) (bool, []string) {
	const (
		white = iota
		gray
		black
	)
	color := map[string]int{}
	var path []string
	var dfs func(n string) bool
	dfs = func(n string) bool {
		switch color[n] {
		case gray:
			path = append(path, n)
			return true
		case black:
			return false
		}
		color[n] = gray
		path = append(path, n)
		for _, d := range g[n] {
			if dfs(d) {
				return true
			}
		}
		path = path[:len(path)-1]
		color[n] = black
		return false
	}
	return dfs(root), path
}

func report(name string, g graph, check func(graph, string) (bool, []string)) {
	cyc, path := check(g, "app")
	if cyc {
		fmt.Printf("  %-34s 循環あり: %s\n", name, strings.Join(path, " -> "))
	} else {
		fmt.Printf("  %-34s 循環なし\n", name)
	}
}

func main() {
	small := graph{ // 一直線の依存
		"app": {"http"}, "http": {"log"}, "log": nil,
	}
	diamond := graph{ // http と db の両方が log に依存する（ひし形）
		"app": {"http", "db"}, "http": {"log"}, "db": {"log"}, "log": nil,
	}
	cyclic := graph{ // 本当の循環: db -> cache -> db
		"app": {"http", "db"}, "http": {"log"}, "db": {"cache"}, "cache": {"db", "log"}, "log": nil,
	}
	checks := []struct {
		name string
		f    func(graph, string) (bool, []string)
	}{{"元のコード", hasCycleBuggy}}
	if len(os.Args) > 1 && os.Args[1] == "fixed" {
		checks = append(checks, struct {
			name string
			f    func(graph, string) (bool, []string)
		}{"修正版（三色）", hasCycle})
	}
	for _, c := range checks {
		fmt.Printf("== %s\n", c.name)
		report("一直線（app→http→log）", small, c.f)
		report("ひし形（http・db → log）", diamond, c.f)
		report("本当の循環（db→cache→db）", cyclic, c.f)
	}
}
