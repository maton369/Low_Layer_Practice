// 読む順番: 前 docs/workers_basics.md の 1 節 → このファイル → 次 run_observe.sh
//
//	使う: runtime（goroutine の数・メモリ）、runtime/pprof（goroutine の一覧）
//
// goroutine の漏れを、作って、見つける。
//
//	leak:     1000 個の goroutine が、バッファなしのチャネルに結果を送る。受け取る側は最初の 1 つだけ受け取って戻る
//	          → 残り 999 個は、受け取る人のいない送信で永久に待つ
//	buffered: 同じことを、容量 1000 のバッファ付きチャネルでする → 送信は待たずに終わり、漏れない
//	cost:     眠っている goroutine を 10 万個作り、スタックのメモリを測る
package main

import (
	"fmt"
	"os"
	"runtime"
	"runtime/pprof"
	"strings"
	"time"
)

func firstResult(buffer int) int {
	results := make(chan int, buffer)
	for i := 0; i < 1000; i++ {
		go func() {
			time.Sleep(time.Millisecond)
			results <- i // buffer 0 なら、受け取る人が来るまでここで待つ
		}()
	}
	return <-results // 最初の 1 つだけ受け取って戻る
}

func report(label string) {
	time.Sleep(100 * time.Millisecond) // 終わる goroutine が終わるのを待つ
	fmt.Printf("%-10s goroutine の数: %d\n", label, runtime.NumGoroutine())
}

func main() {
	report("始め")
	firstResult(1000)
	report("buffered")
	firstResult(0)
	report("leak")

	// pprof の goroutine の一覧（debug=1: 同じ場所で止まっているものをまとめて、数と場所を書く）から、最も多い 1 件を表示する
	var sb strings.Builder
	pprof.Lookup("goroutine").WriteTo(&sb, 1)
	lines := strings.Split(sb.String(), "\n")
	fmt.Println("--- pprof の goroutine の一覧（先頭）")
	for _, line := range lines[:min(8, len(lines))] {
		fmt.Println(line)
	}

	// 費用: 眠っている goroutine 10 万個
	var before, after runtime.MemStats
	runtime.ReadMemStats(&before)
	block := make(chan struct{})
	for i := 0; i < 100000; i++ {
		go func() { <-block }()
	}
	time.Sleep(200 * time.Millisecond)
	runtime.ReadMemStats(&after)
	fmt.Printf("眠っている goroutine 10 万個: スタック %d MiB 増（1 個あたり %d バイト）、goroutine の数 %d\n",
		(after.StackInuse-before.StackInuse)>>20, (after.StackInuse-before.StackInuse)/100000, runtime.NumGoroutine())
	close(block)
	os.Exit(0)
}
