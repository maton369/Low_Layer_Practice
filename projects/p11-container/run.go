// 読む順番 2/4
//
//	前に読む: main.go
//	次に読む: cgroup.go
//	このファイルが使う: cgroup.go、os/exec と syscall（clone の印・cgroup の fd）
//	このファイルを使う: main.go
//
// ホストの側: 引数を読み、cgroup を作り、新しい namespace に "ctr init" を起動し、終わるまで待って片付ける。
//
//	ホスト（ctr run、PID 1234）
//	  1. /sys/fs/cgroup/ctr-1234 を作り、上限を書く（cgroup.go）
//	  2. clone で子を作る。印: NEWPID・NEWNS・NEWUTS・NEWIPC。cgroup の fd を渡して、最初から ctr-1234 に入れる
//	     → 子は /proc/self/exe（= ctr）を "init <rootfs> <コマンド…>" で exec する
//	  3. 子を待つ。子の終わり方を、シェルと同じ終了コードにする
//	  4. memory.events・pids.events を読み、上限に当たっていれば書く。cgroup を消す
package main

import (
	"errors"
	"flag"
	"fmt"
	"os"
	"os/exec"
	"syscall"
)

// runCommand は "ctr run" の引数を受け取り、ctr の終了コードを返す。
//
//	例: args = ["--memory", "32", "/tmp/rootfs", "/probe", "alloc", "64"]
//	    → 上限 32 MiB の cgroup で /probe alloc 64 を動かす。64 MiB に触ろうとして OOM で殺され、137 を返す
func runCommand(args []string) int {
	// 1. 引数。flag は、最初のオプションでない引数（rootfs）で読むのをやめる（その後ろはコマンドの引数）。
	fs := flag.NewFlagSet("run", flag.ContinueOnError)
	memory := fs.Int64("memory", 0, "memory limit in MiB")
	cpus := fs.Float64("cpus", 0, "CPU limit (e.g. 0.5)")
	pids := fs.Int64("pids", 0, "max number of tasks")
	hostname := fs.String("hostname", "container", "hostname in the new UTS namespace")
	if err := fs.Parse(args); err != nil {
		return 2
	}
	rest := fs.Args()
	if len(rest) < 2 {
		usage()
		return 2
	}
	rootfs, command := rest[0], rest[1:]

	// 2. cgroup。上限を 1 つも付けないときも作る（後でホストから、コンテナのプロセスを見つけられるように）。
	dir, err := createCgroup(limits{memoryMiB: *memory, cpus: *cpus, pids: *pids})
	if err != nil {
		fmt.Fprintf(os.Stderr, "ctr: %v\n", err)
		return 1
	}
	defer func() {
		if err := removeCgroup(dir); err != nil {
			fmt.Fprintf(os.Stderr, "ctr: remove cgroup: %v\n", err)
		}
	}()
	cgroupDir, err := os.Open(dir)
	if err != nil {
		fmt.Fprintf(os.Stderr, "ctr: %v\n", err)
		return 1
	}
	defer cgroupDir.Close()

	// 3. 子を起動する。/proc/self/exe は、今動いている ctr 自身の実行ファイル（カーネルが見せる symlink）。
	//    例: 子の argv = ["/proc/self/exe", "init", "container", "/tmp/rootfs", "/probe", "alloc", "64"]
	initArgs := append([]string{"init", *hostname, rootfs}, command...)
	cmd := exec.Command("/proc/self/exe", initArgs...)
	cmd.Stdin, cmd.Stdout, cmd.Stderr = os.Stdin, os.Stdout, os.Stderr
	// コンテナの環境は、ホストの環境を引き継がず、最小限にする（ホストの変数が中に漏れないように）。
	cmd.Env = []string{"PATH=/bin:/usr/bin", "HOME=/"}
	cmd.SysProcAttr = &syscall.SysProcAttr{
		// 新しく作る namespace（clone(2) の印）:
		//   NEWPID: PID の番号を 1 から数え直す（子が PID 1 になる）
		//   NEWNS:  マウントの表を写して別にする（pivot_root や /proc のマウントがホストに見えない）
		//   NEWUTS: ホスト名を別にする
		//   NEWIPC: System V の共有メモリなどを別にする
		// 【簡略化】ネットワーク（NEWNET）とユーザー（NEWUSER）は作らない（SUBJECT.md の範囲外）。
		Cloneflags: syscall.CLONE_NEWPID | syscall.CLONE_NEWNS | syscall.CLONE_NEWUTS | syscall.CLONE_NEWIPC,
		// clone3 の CLONE_INTO_CGROUP: 子を、作られた瞬間から ctr-1234 に入れる【環境（Go 1.20 から、Linux 5.7 から）】。
		// 後から cgroup.procs に書く方法だと、書くまでの間に子が上限なしで動いてしまう。
		UseCgroupFD: true,
		CgroupFD:    int(cgroupDir.Fd()),
		// ctr が先に死んだら、子に SIGKILL を送ってもらう（親のいないコンテナを残さない）。
		Pdeathsig: syscall.SIGKILL,
	}
	if err := cmd.Start(); err != nil {
		fmt.Fprintf(os.Stderr, "ctr: start: %v\n", err)
		return 1
	}

	// 4. 待つ。子の終わり方をシェルと同じ終了コードにする（p23 の status_to_exit_code と同じ）。
	code := 0
	if err := cmd.Wait(); err != nil {
		var exitErr *exec.ExitError
		if !errors.As(err, &exitErr) {
			fmt.Fprintf(os.Stderr, "ctr: wait: %v\n", err)
			return 1
		}
		status := exitErr.Sys().(syscall.WaitStatus)
		if status.Signaled() {
			code = 128 + int(status.Signal())
		} else {
			code = status.ExitStatus()
		}
	}

	// 5. 上限に当たったかを知らせる（コンテナの中のプログラムには、なぜ殺されたかが分からないため）。
	if n := readEvent(dir, "memory.events", "oom_kill"); n > 0 {
		fmt.Fprintf(os.Stderr, "ctr: %d process(es) killed by the OOM killer (memory.max = %d MiB)\n", n, *memory)
	}
	if n := readEvent(dir, "pids.events", "max"); n > 0 {
		fmt.Fprintf(os.Stderr, "ctr: fork refused %d time(s) by pids.max = %d\n", n, *pids)
	}
	return code
}
