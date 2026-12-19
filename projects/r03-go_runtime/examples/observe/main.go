// observe: Go のランタイムの振る舞いを観測する小さなプログラム（r03）。
//
// 読む順番
//
//	前: docs/go_runtime.md（G・M・P、findRunnable、netpoller、割り込み、GC）
//	使われる: examples/run_observe.sh（GODEBUG・GOMAXPROCS・GOGC を変えて、各サブコマンドを動かす）
//	使う: 標準ライブラリだけ（net・syscall・runtime）
//
// サブコマンド:
//
//	threads   200 の goroutine を「netpoller の待ち」と「システムコールの待ち」で眠らせ、OS のスレッドの数を比べる
//	preempt   P を 1 つにして、関数を呼ばずに回り続ける goroutine の横で、main が何 ms で起きられるかを測る
//	gc        生きたデータ（約 64 MiB）を持ったまま、ゴミを作り続けて GC を起こす（gctrace で観測する）
package main

import (
	"fmt"
	"net"
	"os"
	"runtime"
	"strings"
	"sync"
	"syscall"
	"time"
)

func main() {
	if len(os.Args) < 2 {
		fmt.Fprintln(os.Stderr, "usage: observe threads|preempt|gc")
		os.Exit(2)
	}
	switch os.Args[1] {
	case "threads":
		threads()
	case "preempt":
		preempt()
	case "gc":
		gcLoad()
	default:
		fmt.Fprintln(os.Stderr, "unknown subcommand:", os.Args[1])
		os.Exit(2)
	}
}

// osThreads は、このプロセスの OS のスレッドの数を返す（/proc/self/status の Threads: の行）。
//
//	例: "Threads:\t7" → 7
func osThreads() int {
	data, err := os.ReadFile("/proc/self/status")
	if err != nil {
		return -1
	}
	for _, line := range strings.Split(string(data), "\n") {
		var n int
		if _, err := fmt.Sscanf(line, "Threads:\t%d", &n); err == nil {
			return n
		}
	}
	return -1
}

// threads: 待ち方の違いで、OS のスレッドの数がどう変わるかを見る。
//
//	netpoller の待ち: TCP の Read は、データが無いと gopark で goroutine だけを眠らせ、M（スレッド）は別の G を動かす。
//	                  fd は epoll に登録され、データが来たら netpoll が goroutine を起こす → スレッドは増えない
//	システムコールの待ち: syscall.Nanosleep は、M ごとカーネルの中で眠る。sysmon が P を取り上げ（retake → handoffp）、
//	                  別の M に渡すので、眠る M の数だけスレッドが増えうる
//
//	例（GOMAXPROCS=2 の 1 回の実行）:  開始 5 → netpoller で 200 待ち 6 → システムコールで 200 待ち 150 くらい
func threads() {
	const n = 200
	fmt.Printf("GOMAXPROCS=%d start: threads=%d\n", runtime.GOMAXPROCS(0), osThreads())

	// 1. netpoller の待ち。ループバックの TCP の接続を n 本作り、受け側の n 個の goroutine に Read させる（送らない）
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		panic(err)
	}
	defer ln.Close()
	var clients []net.Conn
	var wg sync.WaitGroup
	for i := 0; i < n; i++ {
		c, err := net.Dial("tcp", ln.Addr().String())
		if err != nil {
			panic(err)
		}
		clients = append(clients, c)
		s, err := ln.Accept()
		if err != nil {
			panic(err)
		}
		wg.Add(1)
		go func(conn net.Conn) {
			defer wg.Done()
			buf := make([]byte, 1)
			conn.Read(buf) // データが来るまで、goroutine だけが眠る（poll_runtime_pollWait → netpollblock → gopark）
		}(s)
	}
	time.Sleep(300 * time.Millisecond)
	fmt.Printf("netpoll wait x%d: threads=%d goroutines=%d\n", n, osThreads(), runtime.NumGoroutine())
	for _, c := range clients {
		c.Close() // 受け側の Read が EOF で戻り、goroutine が終わる
	}
	wg.Wait()

	// 2. システムコールの待ち。n 個の goroutine に、それぞれ 1 秒の nanosleep をさせる
	var wg2 sync.WaitGroup
	for i := 0; i < n; i++ {
		wg2.Add(1)
		go func() {
			defer wg2.Done()
			ts := syscall.NsecToTimespec(int64(time.Second))
			syscall.Nanosleep(&ts, nil) // M ごとカーネルで眠る（entersyscall → exitsyscall）
		}()
	}
	time.Sleep(500 * time.Millisecond)
	fmt.Printf("syscall wait x%d: threads=%d goroutines=%d\n", n, osThreads(), runtime.NumGoroutine())
	wg2.Wait()
	fmt.Printf("after: threads=%d (Go は作ったスレッドを、すぐには終わらせない)\n", osThreads())
}

// spin は、関数を一切呼ばない回り続けるループ（足し算だけ）。関数の入口での割り込みの確かめ（協調的な割り込み）が効かない。
//
//	【観測】最初は条件に time.Now() を使ったが、time.Now は Go の関数なので、その入口の確かめで止まれてしまい、
//	asyncpreemptoff=1 でも main がすぐ動けた。そのため、回数だけで止める形にした
//	例: n = 2_000_000_000 で、この VM では 1 秒前後（回数と時間の関係は CPU による）
//
//go:noinline
func spin(n int) int {
	x := 0
	for i := 0; i < n; i++ {
		x += i ^ (x >> 3)
	}
	return x
}

// preempt: P が 1 つのとき、回り続ける goroutine の横で、main の goroutine がどれだけ待たされるかを測る。
//
//	非同期の割り込みがある（既定）: sysmon が 10 ms（forcePreemptNS）を超えた G に SIGURG を送り、
//	                              asyncPreempt で止める → main は約 10〜20 ms で動ける
//	GODEBUG=asyncpreemptoff=1:    回り続ける G が終わる（1 秒前後）まで、main は動けない
var sink int // spin の結果を捨てさせない（コンパイラにループを消させない）

func preempt() {
	runtime.GOMAXPROCS(1)
	done := make(chan time.Duration)
	// go 文で作った G は、P の runnext に入る（newproc → runqput(pp, newg, true)）。main はそのまま続く
	go func() {
		t := time.Now()
		sink = spin(2_000_000_000)
		done <- time.Since(t)
	}()
	start := time.Now()
	// main が眠る → P が空く → runnext の回る G が動き出す。1 ms 後にタイマーが main を起こしたいが、
	// main が動けるのは、回る G が P を手放してから（割り込まれるか、終わるか）
	time.Sleep(time.Millisecond)
	woke := time.Since(start)
	spun := <-done
	fmt.Printf("asyncpreemptoff=%v: main woke after %v (wanted 1ms); spinner ran %v\n",
		strings.Contains(os.Getenv("GODEBUG"), "asyncpreemptoff=1"), woke.Round(time.Millisecond), spun.Round(time.Millisecond))
}

// gcLoad: 約 64 MiB の生きたデータを持ったまま、短命のゴミを作り続けて、GC を何回か起こす。
//
//	例（GOGC=100）: 生きている 64 MiB → ヒープの目標は約 2 倍の 128 MiB 前後（gctrace の "MB goal"）
var keep [][]byte

func gcLoad() {
	for i := 0; i < 64; i++ {
		keep = append(keep, make([]byte, 1<<20)) // 1 MiB を 64 個、最後まで生かす
	}
	var sink []byte
	for i := 0; i < 400; i++ {
		sink = make([]byte, 1<<20) // すぐゴミになる 1 MiB
		sink[0] = byte(i)
	}
	runtime.KeepAlive(sink)
	runtime.KeepAlive(keep)
	fmt.Printf("gc: NumGC=%d\n", numGC())
}

func numGC() uint32 {
	var ms runtime.MemStats
	runtime.ReadMemStats(&ms)
	return ms.NumGC
}
