// 読む順番 1/4（全体の順番と前提は docs/container_basics.md の「読む順番」）
//
//	前に読む: docs/container_basics.md
//	次に読む: run.go
//	このファイルが使う: run.go（ctr run）、init.go（ctr init）
//	このファイルを使う: なし（プログラムの入口）
//
// ctr: 小さなコンテナランタイム。
//
//	ctr run [--memory MiB] [--cpus 小数] [--pids 数] [--hostname 名前] <rootfs> <コマンド> [引数…]
//
// 1 つのプログラムが、2 つの役を持つ。
//
//	ctr run …   （ホストの側）cgroup を作り、新しい namespace に自分自身（/proc/self/exe init …）を起動して待つ
//	ctr init …  （コンテナの側。PID 1）rootfs を / にし、/proc をマウントし、ホスト名を決め、コマンドに exec する
//
// 2 つに分ける理由: namespace を作るのは clone（Go では exec.Cmd の SysProcAttr.Cloneflags）で、新しい namespace の中で
// 最初に動くのは、新しく exec されたプログラムになる。Go のプログラムは複数のスレッドで動くので、fork の後に
// exec せずに Go のコードを続けることができない【環境（Go の syscall.ForkExec は fork と exec を必ず組で行う）】。
// そこで、自分自身を init という引数で exec し直し、namespace の中での準備を init の側で行う（runc も同じ形）。
package main

import (
	"fmt"
	"os"
)

func usage() {
	fmt.Fprintln(os.Stderr, "usage: ctr run [--memory MiB] [--cpus N] [--pids N] [--hostname NAME] <rootfs> <command> [args...]")
}

func main() {
	if len(os.Args) < 2 {
		usage()
		os.Exit(2)
	}
	switch os.Args[1] {
	case "run":
		// 例: ctr run --memory 32 /tmp/rootfs /bin/sh -c 'echo $$' → 子の終わり方（0）で終わる
		os.Exit(runCommand(os.Args[2:]))
	case "init":
		// run.go が新しい namespace の中で起動する。ここから戻るのは失敗のときだけ（成功すれば exec で置き換わる）。
		initContainer(os.Args[2:])
		os.Exit(127)
	default:
		usage()
		os.Exit(2)
	}
}
