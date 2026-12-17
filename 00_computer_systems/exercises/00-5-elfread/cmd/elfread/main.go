// elfread はセクションの一覧を readelf -S に近い形で表示する。
//
//	go run ./cmd/elfread <ELF ファイル>
package main

import (
	"fmt"
	"os"

	elfread "lowlayer/exercises/00-5-elfread"
)

func main() {
	if len(os.Args) != 2 {
		fmt.Fprintln(os.Stderr, "usage: elfread <file>")
		os.Exit(2)
	}
	fh, err := os.Open(os.Args[1])
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	defer fh.Close()
	f, err := elfread.Parse(fh)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	fmt.Printf("type=%d machine=%d entry=%#x\n", f.Type, f.Machine, f.Entry)
	for i, s := range f.Sections {
		c := ""
		if s.Flags&0x800 != 0 {
			c = " (compressed)"
		}
		fmt.Printf("[%2d] %-20s type=%-2d addr=%#08x off=%#08x size=%#x%s\n", i, s.Name, s.Type, s.Addr, s.Offset, s.Size, c)
	}
	if syms, err := f.Symbols(); err == nil {
		fmt.Printf("symbols: %d\n", len(syms))
	} else {
		fmt.Println("symbols:", err)
	}
}
