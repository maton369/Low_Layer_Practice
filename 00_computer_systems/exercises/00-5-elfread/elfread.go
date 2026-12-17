// Package elfread は ELF64・リトルエンディアンのファイルから、ヘッダ・セクション・シンボルを読む。
// 設計は 00_computer_systems/DESIGN.md の 00-5。形式の定義は System V ABI の ELF の章（gABI）と
// /usr/include/elf.h の Elf64_Ehdr・Elf64_Shdr・Elf64_Sym。
//
// 入力は信頼しない: 長さ・オフセット・番号はすべて範囲を検査し、壊れたファイルでは panic せずにエラーを返す。
package elfread

import (
	"encoding/binary"
	"errors"
	"fmt"
	"io"
)

var (
	ErrTruncated   = errors.New("elfread: truncated")
	ErrNotELF      = errors.New("elfread: not an ELF file")
	ErrUnsupported = errors.New("elfread: unsupported ELF class or byte order")
	ErrMalformed   = errors.New("elfread: malformed")
	ErrNoSymbols   = errors.New("elfread: no symbol table")
)

const (
	ehdrSize = 64 // Elf64_Ehdr
	shdrSize = 64 // Elf64_Shdr
	symSize  = 24 // Elf64_Sym

	shtSymtab    = 2
	shnLoreserve = 0xff00 // これ以上のセクション番号は特別な意味を持つ（SHN_XINDEX など）
)

var le = binary.LittleEndian

// File はファイルの解析結果。r は Symbols のために保持する（呼び出し元が閉じるまで有効であること）。
type File struct {
	Type     uint16 // e_type（ET_EXEC=2, ET_DYN=3 など）
	Machine  uint16 // e_machine（EM_AARCH64=183 など）
	Entry    uint64 // e_entry（実行を始めるアドレス）
	Sections []Section
	r        io.ReaderAt
}

type Section struct {
	Name   string
	Type   uint32
	Flags  uint64 // sh_flags（SHF_ALLOC=0x2、SHF_EXECINSTR=0x4、SHF_COMPRESSED=0x800 など）
	Addr   uint64 // 実行時のアドレス（読み込まれないセクションは 0）
	Offset uint64 // ファイル内の位置
	Size   uint64 // ファイル上の大きさ（sh_size）。SHF_COMPRESSED なら圧縮後の大きさで、展開はしない
	Link   uint32 // 関連するセクションの番号（.symtab なら名前の文字列表 .strtab）
}

type Symbol struct {
	Name  string
	Value uint64
	Size  uint64
}

// readAt は r の off から n バイト読む。足りなければ ErrTruncated。
func readAt(r io.ReaderAt, off, n uint64) ([]byte, error) {
	if off+n < off { // 足し算の折り返し（00-1）
		return nil, fmt.Errorf("%w: offset %#x + size %#x overflows", ErrMalformed, off, n)
	}
	const maxRead = 1 << 30 // 壊れた size で巨大な確保をしないための上限
	if n > maxRead {
		return nil, fmt.Errorf("%w: size %#x too large", ErrMalformed, n)
	}
	b := make([]byte, n)
	got, err := r.ReadAt(b, int64(off))
	if uint64(got) < n {
		if err == nil || errors.Is(err, io.EOF) {
			return nil, ErrTruncated
		}
		return nil, err
	}
	return b, nil
}

// cstring は文字列表 tab の off から NUL までを返す。
func cstring(tab []byte, off uint32) (string, error) {
	if uint64(off) >= uint64(len(tab)) {
		return "", fmt.Errorf("%w: string offset %d outside table of %d bytes", ErrMalformed, off, len(tab))
	}
	for i := int(off); i < len(tab); i++ {
		if tab[i] == 0 {
			return string(tab[off:i]), nil
		}
	}
	return "", fmt.Errorf("%w: unterminated string at %d", ErrMalformed, off)
}

// Parse はヘッダとセクションヘッダ表を読み、セクション名を解決する。
// 拡張番号（e_shnum == 0 や e_shstrndx == SHN_XINDEX。セクションが 65280 個以上のとき）は扱わず ErrUnsupported を返す。
func Parse(r io.ReaderAt) (*File, error) {
	h, err := readAt(r, 0, ehdrSize)
	if err != nil {
		return nil, err
	}
	if h[0] != 0x7f || h[1] != 'E' || h[2] != 'L' || h[3] != 'F' {
		return nil, ErrNotELF
	}
	if h[4] != 2 || h[5] != 1 { // EI_CLASS = ELFCLASS64、EI_DATA = ELFDATA2LSB
		return nil, ErrUnsupported
	}
	f := &File{
		Type:    le.Uint16(h[16:]),
		Machine: le.Uint16(h[18:]),
		Entry:   le.Uint64(h[24:]),
		r:       r,
	}
	shoff := le.Uint64(h[40:])
	shentsize := le.Uint16(h[58:])
	shnum := le.Uint16(h[60:])
	shstrndx := le.Uint16(h[62:])
	if shnum == 0 {
		if shoff != 0 {
			return nil, ErrUnsupported // 拡張番号
		}
		return f, nil // セクションなし
	}
	if shentsize != shdrSize {
		return nil, fmt.Errorf("%w: e_shentsize %d", ErrMalformed, shentsize)
	}
	if shstrndx >= shnLoreserve {
		return nil, ErrUnsupported
	}
	if shstrndx >= shnum {
		return nil, fmt.Errorf("%w: e_shstrndx %d >= e_shnum %d", ErrMalformed, shstrndx, shnum)
	}

	tab, err := readAt(r, shoff, uint64(shnum)*shdrSize)
	if err != nil {
		return nil, err
	}
	nameOff := make([]uint32, shnum)
	f.Sections = make([]Section, shnum)
	for i := range f.Sections {
		e := tab[i*shdrSize : (i+1)*shdrSize]
		nameOff[i] = le.Uint32(e[0:])
		f.Sections[i] = Section{
			Type:   le.Uint32(e[4:]),
			Flags:  le.Uint64(e[8:]),
			Addr:   le.Uint64(e[16:]),
			Offset: le.Uint64(e[24:]),
			Size:   le.Uint64(e[32:]),
			Link:   le.Uint32(e[40:]),
		}
	}
	strs := f.Sections[shstrndx]
	names, err := readAt(r, strs.Offset, strs.Size)
	if err != nil {
		return nil, err
	}
	for i := range f.Sections {
		if f.Sections[i].Name, err = cstring(names, nameOff[i]); err != nil {
			return nil, fmt.Errorf("section %d name: %w", i, err)
		}
	}
	return f, nil
}

// Symbols は .symtab（静的シンボル表）のシンボルを、index 0（未定義を表す空のエントリ）を除いて返す。
// strip されたファイルには .symtab がなく ErrNoSymbols を返す（動的シンボル表 .dynsym は読まない）。
func (f *File) Symbols() ([]Symbol, error) {
	for _, s := range f.Sections {
		if s.Type != shtSymtab {
			continue
		}
		if s.Size%symSize != 0 {
			return nil, fmt.Errorf("%w: .symtab size %d is not a multiple of %d", ErrMalformed, s.Size, symSize)
		}
		if int(s.Link) >= len(f.Sections) {
			return nil, fmt.Errorf("%w: .symtab link %d", ErrMalformed, s.Link)
		}
		str := f.Sections[s.Link]
		names, err := readAt(f.r, str.Offset, str.Size)
		if err != nil {
			return nil, err
		}
		raw, err := readAt(f.r, s.Offset, s.Size)
		if err != nil {
			return nil, err
		}
		n := len(raw) / symSize
		syms := make([]Symbol, 0, max(n-1, 0))
		for i := 1; i < n; i++ {
			e := raw[i*symSize : (i+1)*symSize]
			name, err := cstring(names, le.Uint32(e[0:]))
			if err != nil {
				return nil, fmt.Errorf("symbol %d name: %w", i, err)
			}
			syms = append(syms, Symbol{Name: name, Value: le.Uint64(e[8:]), Size: le.Uint64(e[16:])})
		}
		return syms, nil
	}
	return nil, ErrNoSymbols
}
