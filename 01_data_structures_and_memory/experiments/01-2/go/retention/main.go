// 01-2 Investigate: ジョブのキューを処理するワーカー。キューの長さは常に数件なのに、
// 処理を終えたジョブのメモリが解放されない。
//
// 最初に 1000 件がまとめて届き（バースト）、その後は 1 件届くごとに 1 件処理する。
// 各ジョブは 100 KiB の payload を持つ。
package main

import (
	"fmt"
	"os"
	"runtime"
)

type job struct {
	id      int
	payload []byte
}

func newJob(id int) *job { return &job{id: id, payload: make([]byte, 100<<10)} }

// sliceQueue は slice の先頭から取り出すキュー。
type sliceQueue struct{ q []*job }

func (s *sliceQueue) push(j *job) { s.q = append(s.q, j) }
func (s *sliceQueue) pop() *job {
	j := s.q[0]
	s.q = s.q[1:]
	return j
}
func (s *sliceQueue) len() int { return len(s.q) }
func (s *sliceQueue) cap() int { return cap(s.q) }

// fixedQueue は取り出した位置を nil にしてから進める版。
type fixedQueue struct{ q []*job }

func (s *fixedQueue) push(j *job) { s.q = append(s.q, j) }
func (s *fixedQueue) pop() *job {
	j := s.q[0]
	s.q[0] = nil // 底の配列からの参照を消し、GC が回収できるようにする
	s.q = s.q[1:]
	return j
}
func (s *fixedQueue) len() int { return len(s.q) }
func (s *fixedQueue) cap() int { return cap(s.q) }

type queue interface {
	push(*job)
	pop() *job
	len() int
	cap() int // 先頭から取り出すたびに減り、0 になった次の push で新しい底の配列に移る
}

func heapMiB() float64 {
	runtime.GC()
	var m runtime.MemStats
	runtime.ReadMemStats(&m)
	return float64(m.HeapAlloc) / (1 << 20)
}

func run(name string, q queue) {
	fmt.Printf("== %s\n", name)
	id := 0
	for range 1000 { // バースト
		q.push(newJob(id))
		id++
	}
	for range 995 { // バーストをほぼ処理し終える
		_ = q.pop()
	}
	fmt.Printf("  バースト処理後: len=%d cap=%d heap=%.1f MiB\n", q.len(), q.cap(), heapMiB())
	for step := 1; step <= 3000; step++ { // 定常状態: 1 件届き、1 件処理する
		q.push(newJob(id))
		id++
		_ = q.pop()
		if step == 10 || step == 20 || step == 30 || step%1000 == 0 {
			fmt.Printf("  定常 %4d 件後: len=%d cap=%d heap=%.1f MiB\n", step, q.len(), q.cap(), heapMiB())
		}
	}
}

func main() {
	if len(os.Args) > 1 && os.Args[1] == "fixed" {
		run("取り出した位置を nil にする", &fixedQueue{})
		return
	}
	run("slice の先頭から取り出す", &sliceQueue{})
}
