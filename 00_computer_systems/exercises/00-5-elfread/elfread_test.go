package elfread

import (
	"bytes"
	"debug/elf"
	"errors"
	"os"
	"os/exec"
	"path/filepath"
	"sync"
	"testing"
)

// テスト用のバイナリとして testdata/hello を go build する。テスト自身の実行ファイルは
// .symtab が削られていて（00-5 の RESULTS）、シンボルの照合に使えないため。
// 参照実装は標準ライブラリの debug/elf。
var (
	fixtureOnce sync.Once
	fixture     []byte
	fixtureErr  error
)

func fixtureBytes(t *testing.T) []byte {
	t.Helper()
	fixtureOnce.Do(func() {
		dir, err := os.MkdirTemp("", "elfread")
		if err != nil {
			fixtureErr = err
			return
		}
		defer os.RemoveAll(dir)
		out := filepath.Join(dir, "hello")
		cmd := exec.Command("go", "build", "-o", out, "./testdata/hello")
		if msg, err := cmd.CombinedOutput(); err != nil {
			fixtureErr = errors.New(string(msg))
			return
		}
		fixture, fixtureErr = os.ReadFile(out)
	})
	if fixtureErr != nil {
		t.Fatal(fixtureErr)
	}
	return fixture
}

func TestHeaderAndSectionsMatchDebugElf(t *testing.T) {
	b := fixtureBytes(t)
	got, err := Parse(bytes.NewReader(b))
	if err != nil {
		t.Fatal(err)
	}
	want, err := elf.NewFile(bytes.NewReader(b))
	if err != nil {
		t.Fatal(err)
	}
	if got.Type != uint16(want.Type) || got.Machine != uint16(want.Machine) || got.Entry != want.Entry {
		t.Fatalf("header: got type=%d machine=%d entry=%#x, want %d %d %#x",
			got.Type, got.Machine, got.Entry, want.Type, want.Machine, want.Entry)
	}
	if len(got.Sections) != len(want.Sections) {
		t.Fatalf("section count: got %d, want %d", len(got.Sections), len(want.Sections))
	}
	for i, ws := range want.Sections {
		gs := got.Sections[i]
		// debug/elf の Size は圧縮されたセクション（SHF_COMPRESSED）では展開後の大きさなので、
		// ファイル上の大きさ FileSize と比べる。Go のリンカは DWARF を圧縮する（00-5 の RESULTS）。
		if gs.Name != ws.Name || gs.Type != uint32(ws.Type) || gs.Flags != uint64(ws.Flags) ||
			gs.Addr != ws.Addr || gs.Offset != ws.Offset || gs.Size != ws.FileSize {
			t.Errorf("section %d: got %+v, want name=%q type=%d flags=%#x addr=%#x off=%#x filesize=%#x",
				i, gs, ws.Name, ws.Type, ws.Flags, ws.Addr, ws.Offset, ws.FileSize)
		}
	}
}

func TestSymbolsMatchDebugElf(t *testing.T) {
	b := fixtureBytes(t)
	f, err := Parse(bytes.NewReader(b))
	if err != nil {
		t.Fatal(err)
	}
	got, err := f.Symbols()
	if err != nil {
		t.Fatal(err)
	}
	ef, _ := elf.NewFile(bytes.NewReader(b))
	want, err := ef.Symbols() // debug/elf は先頭の空のシンボル（index 0）を除いて返す
	if err != nil {
		t.Fatal(err)
	}
	if len(got) != len(want) {
		t.Fatalf("symbol count: got %d, want %d", len(got), len(want))
	}
	for i := range want {
		if got[i].Name != want[i].Name || got[i].Value != want[i].Value || got[i].Size != want[i].Size {
			t.Fatalf("symbol %d: got %+v, want %q %#x %d", i, got[i], want[i].Name, want[i].Value, want[i].Size)
		}
	}
	// main.main（Go のプログラムの main 関数）のシンボルが見つかること。
	found := false
	for _, s := range got {
		if s.Name == "main.main" {
			found = s.Value != 0
		}
	}
	if !found {
		t.Error("symbol main.main not found")
	}
}

func TestRejectsInvalidInput(t *testing.T) {
	b := fixtureBytes(t)
	cases := []struct {
		name string
		data []byte
		want error
	}{
		{"empty", nil, ErrTruncated},
		{"not ELF", []byte("#!/bin/sh\necho hi\n" + string(make([]byte, 64))), ErrNotELF},
		{"32-bit", func() []byte { c := bytes.Clone(b[:64]); c[4] = 1; return c }(), ErrUnsupported},
		{"big-endian", func() []byte { c := bytes.Clone(b[:64]); c[5] = 2; return c }(), ErrUnsupported},
		{"header only (section table missing)", bytes.Clone(b[:64]), ErrTruncated},
		{"section name index out of range", func() []byte {
			c := bytes.Clone(b)
			// e_shstrndx = 0x7FFF（セクション数より大きい）。0xFFFF は SHN_XINDEX という予約値なので使わない。
			c[62], c[63] = 0xFF, 0x7F
			return c
		}(), ErrMalformed},
	}
	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			_, err := Parse(bytes.NewReader(tc.data))
			if !errors.Is(err, tc.want) {
				t.Fatalf("got %v, want %v", err, tc.want)
			}
		})
	}
}
