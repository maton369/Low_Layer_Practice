// テスト用の小さなプログラム。コンテナの rootfs に静的リンクで入れ、中から見えるものを書く。
//
//	probe pid          自分の PID
//	probe ls <dir>     ディレクトリの中の名前（並べ替えて 1 行ずつ）
//	probe procs        /proc に見える PID の数
//	probe alloc <MiB>  MiB だけ確保して全部のページに書き、"allocated" と書く
//	probe spin <ms>    壁時計で ms のあいだ CPU を回し、その間に使えた CPU の時間（ms）を書く
//	probe sleep <ms>   ms 眠る
//	probe cat <file>    ファイルの中身を書く（rootfs に cat はない）
package main

import (
	"fmt"
	"os"
	"sort"
	"strconv"
	"syscall"
	"time"
)

func main() {
	if len(os.Args) < 2 {
		os.Exit(2)
	}
	arg := 0
	if len(os.Args) > 2 {
		arg, _ = strconv.Atoi(os.Args[2])
	}
	switch os.Args[1] {
	case "pid":
		fmt.Println(os.Getpid())
	case "ls":
		entries, err := os.ReadDir(os.Args[2])
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		names := []string{}
		for _, e := range entries {
			names = append(names, e.Name())
		}
		sort.Strings(names)
		for _, n := range names {
			fmt.Println(n)
		}
	case "procs":
		entries, _ := os.ReadDir("/proc")
		count := 0
		for _, e := range entries {
			if _, err := strconv.Atoi(e.Name()); err == nil {
				count++
			}
		}
		fmt.Println(count)
	case "alloc":
		buf := make([]byte, arg<<20)
		for i := 0; i < len(buf); i += 4096 {
			buf[i] = 1 // 触って初めて物理ページが対応する（p18 の要求時ページング）
		}
		fmt.Println("allocated")
	case "spin":
		start := time.Now()
		for time.Since(start) < time.Duration(arg)*time.Millisecond {
		}
		var usage syscall.Rusage
		syscall.Getrusage(syscall.RUSAGE_SELF, &usage)
		cpu := time.Duration(usage.Utime.Nano() + usage.Stime.Nano())
		fmt.Println(cpu.Milliseconds())
	case "cat":
		data, err := os.ReadFile(os.Args[2])
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		os.Stdout.Write(data)
	case "sleep":
		time.Sleep(time.Duration(arg) * time.Millisecond)
	default:
		os.Exit(2)
	}
}
