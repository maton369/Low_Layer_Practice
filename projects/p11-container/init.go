// 読む順番 4/4
//
//	前に読む: cgroup.go
//	次に読む: なし（tests/run_tests.sh で動きを確かめる）
//	このファイルが使う: syscall（mount・pivot_root・sethostname・exec）
//	このファイルを使う: main.go（"ctr init"）
//
// コンテナの側（新しい namespace の中の PID 1）: ファイルシステムの見え方を rootfs に付け替えてから、コマンドに exec する。
//
//	マウントの表（この子の mount namespace。ホストからは見えない）
//	  前                                   後
//	  /             ホストの /             /             rootfs（例: /tmp/rootfs）
//	  /tmp/rootfs   （ただのディレクトリ）   /proc         この PID namespace の proc
//	  /proc         ホストの PID が見える    （ホストの / は外してあるので、たどれない）
package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"syscall"
)

// initContainer は "ctr init <hostname> <rootfs> <コマンド…>" を受け取る。成功すればコマンドに置き換わり、戻らない。
//
//	例: args = ["container", "/tmp/rootfs", "/bin/sh", "-c", "echo $$"] → sh が PID 1 として "1" を書く
func initContainer(args []string) {
	if len(args) < 3 {
		fmt.Fprintln(os.Stderr, "ctr init: missing arguments")
		return
	}
	hostname, rootfs, command := args[0], args[1], args[2:]
	if err := setupRoot(rootfs); err != nil {
		fmt.Fprintf(os.Stderr, "ctr init: %v\n", err)
		return
	}
	// ホスト名は、この UTS namespace の中だけで変わる（ホストの hostname は変わらない）。
	if err := syscall.Sethostname([]byte(hostname)); err != nil {
		fmt.Fprintf(os.Stderr, "ctr init: sethostname: %v\n", err)
		return
	}
	// コマンドを、新しい / の中の PATH で探す（例: "sh" → "/bin/sh"）。
	path, err := exec.LookPath(command[0])
	if err != nil {
		fmt.Fprintf(os.Stderr, "ctr init: %v\n", err)
		return
	}
	// exec: このプロセス（PID 1）をコマンドに置き換える。以後、コマンドが PID 1 になる。
	// 【簡略化】ゾンビを回収する init（p23・tini）を挟まない。PID 1 になったコマンドが、孤児を回収しなければ残る。
	err = syscall.Exec(path, command, os.Environ())
	fmt.Fprintf(os.Stderr, "ctr init: exec %s: %v\n", path, err)
}

// setupRoot は、rootfs を新しい / にし、/proc をマウントし直す。
func setupRoot(rootfs string) error {
	// 1. マウントの変化を、ホストに伝えないようにする。
	//    Docker の / は「共有（shared）」の伝わり方のことがあり、そのままでは、この後の bind mount や /proc の
	//    マウントがホストの側にも現れる【仕様（mount_namespaces(7) の shared subtree）】。MS_REC で下の全部に適用する。
	if err := syscall.Mount("", "/", "", syscall.MS_REC|syscall.MS_PRIVATE, ""); err != nil {
		return fmt.Errorf("make / private: %w", err)
	}
	// 2. rootfs を、自分自身の上に bind mount する。pivot_root は「新しい / がマウントポイントであること」を求める
	//    【仕様（pivot_root(2)）】。ただのディレクトリ /tmp/rootfs を、マウントポイントにするための定石。
	if err := syscall.Mount(rootfs, rootfs, "", syscall.MS_BIND|syscall.MS_REC, ""); err != nil {
		return fmt.Errorf("bind rootfs: %w", err)
	}
	// 3. pivot_root(新しい /, 古い / を置く場所): / を rootfs に付け替え、古い / を rootfs/.oldroot に移す。
	//      前: / = ホスト、/tmp/rootfs = rootfs
	//      後: / = rootfs、/.oldroot = ホストの /
	//    chroot との違い: chroot はこのプロセスの「/ の見え方」だけを変え、古い / はマウントとして残る（抜け出せる）。
	//    pivot_root はマウントの表の / を入れ替えるので、次の手順で古い / を外せば、ホストのファイルに戻る道がなくなる。
	oldRoot := filepath.Join(rootfs, ".oldroot")
	if err := os.MkdirAll(oldRoot, 0o700); err != nil {
		return err
	}
	if err := syscall.PivotRoot(rootfs, oldRoot); err != nil {
		return fmt.Errorf("pivot_root: %w", err)
	}
	if err := os.Chdir("/"); err != nil {
		return err
	}
	// 4. この PID namespace の proc をマウントする。ホストの /proc のままだと、ps などがホストのプロセスを見てしまう。
	if err := os.MkdirAll("/proc", 0o555); err != nil {
		return err
	}
	if err := syscall.Mount("proc", "/proc", "proc", syscall.MS_NOSUID|syscall.MS_NOEXEC|syscall.MS_NODEV, ""); err != nil {
		return fmt.Errorf("mount proc: %w", err)
	}
	// 5. 古い /（ホスト）を外す。MNT_DETACH: 使っている人がいても、名前だけ先に外す（使い終わったら消える）。
	if err := syscall.Unmount("/.oldroot", syscall.MNT_DETACH); err != nil {
		return fmt.Errorf("unmount old root: %w", err)
	}
	return os.Remove("/.oldroot")
}
