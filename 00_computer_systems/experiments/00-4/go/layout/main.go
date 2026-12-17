// 00-4 Step 3: Go の構造体の大きさとフィールドの位置。Go のコンパイラはフィールドを並べ替えない。
package main

import (
	"fmt"
	"unsafe"
)

type mixed struct {
	a byte
	x int64
	b byte
}

type sorted struct {
	x int64
	a byte
	b byte
}

func main() {
	var m mixed
	var s sorted
	fmt.Printf("mixed  size=%2d align=%d  a@%d x@%d b@%d\n", unsafe.Sizeof(m), unsafe.Alignof(m),
		unsafe.Offsetof(m.a), unsafe.Offsetof(m.x), unsafe.Offsetof(m.b))
	fmt.Printf("sorted size=%2d align=%d  x@%d a@%d b@%d\n", unsafe.Sizeof(s), unsafe.Alignof(s),
		unsafe.Offsetof(s.x), unsafe.Offsetof(s.a), unsafe.Offsetof(s.b))
}
