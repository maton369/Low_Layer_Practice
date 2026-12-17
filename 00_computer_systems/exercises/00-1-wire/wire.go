// Package wire は、整数をプロセス・マシン間で受け渡せるバイト列に変換する。
// 形式と不変条件は ../../DESIGN.md の「00-1 バイナリエンコーダ・デコーダ」を参照。
//
// 原理を学ぶ演習のため、encoding/binary は使わない（テストでの答え合わせにだけ使う）。
// 出力はすべて CPU のエンディアンに依存しない: 値への演算（シフトと AND）だけでバイトを作るため。
package wire

import "errors"

var (
	// ErrShortBuffer は、固定長のデコードで入力のバイト数が足りないことを示す。
	ErrShortBuffer = errors.New("wire: short buffer")
	// ErrTruncated は、varint の継続ビットが 1 のまま入力が終わったことを示す。
	ErrTruncated = errors.New("wire: truncated varint")
	// ErrOverflow は、varint が uint64 に収まらない（10 バイトを超える、または 10 バイト目が 1 より大きい）ことを示す。
	ErrOverflow = errors.New("wire: varint overflows uint64")
)

// MaxVarintLen64 は uint64 の varint の最大バイト数。64 ビットを 7 ビットずつ区切ると 10 グループになる。
const MaxVarintLen64 = 10

// AppendUint32BE は v をビッグエンディアンの 4 バイトにして dst の後ろに追加し、その結果を返す。
// dst の容量が足りなければ append が新しい配列を確保する（呼び出し側は戻り値を使うこと）。
func AppendUint32BE(dst []byte, v uint32) []byte {
	// 最上位バイトから順に追加する。byte() は下位 8 ビットへの切り詰めなので、右シフトで目的のバイトを最下位に移してから変換する。
	return append(dst, byte(v>>24), byte(v>>16), byte(v>>8), byte(v))
}

// Uint32BE は src の先頭 4 バイトをビッグエンディアンの uint32 として読む。
// 4 バイトより後ろは読まない。src が 4 バイト未満なら ErrShortBuffer を返す。
func Uint32BE(src []byte) (uint32, error) {
	if len(src) < 4 {
		return 0, ErrShortBuffer
	}
	// byte のまま左シフトすると 8 ビットの範囲外に出たビットが消えるため、先に uint32 に広げる。
	return uint32(src[0])<<24 | uint32(src[1])<<16 | uint32(src[2])<<8 | uint32(src[3]), nil
}

// AppendUvarint は v を varint（unsigned LEB128）にして dst の後ろに追加し、その結果を返す。
// 出力は最短の表現で、長さは 1〜MaxVarintLen64 バイト。
func AppendUvarint(dst []byte, v uint64) []byte {
	// 不変条件: ループの各回の開始時点で、v は「まだ出力していない上位のビット」だけを持つ。
	for v >= 0x80 {
		dst = append(dst, byte(v)|0x80) // 下位 7 ビット + 継続ビット。byte() で 8 ビット目以上は捨てられ、継続ビットで上書きされる
		v >>= 7
	}
	// ここで v < 0x80 なので、継続ビット（0x80）は 0 のまま最後のバイトになる。v = 0 でも 00 を 1 バイト出す。
	return append(dst, byte(v))
}

// Uvarint は src の先頭から varint を 1 つ読み、値と読んだバイト数 n を返す。
// 成功時は 1 <= n <= MaxVarintLen64 で、src[n:] は読まない。
// 失敗時は n = 0 で、ErrTruncated か ErrOverflow を返す。どんな入力でも panic しない。
// 最短でない表現（例: 81 00）も受け付ける。
func Uvarint(src []byte) (v uint64, n int, err error) {
	// シフト量は uint の累積変数にする。int の式（7*i）だと、Go の「負のシフト量は panic」という規則のために
	// 符号の検査と panic 呼び出しが挿入され、乗算も毎周行われる（00-1 Investigate、RESULTS.md）。
	var s uint
	for i, b := range src {
		if b < 0x80 { // 継続ビットが 0: このバイトで終わり
			// 10 バイト目に入るのは uint64 の最上位ビット（63 = 7*9）の 1 ビットだけ。
			if i == MaxVarintLen64-1 && b > 1 {
				return 0, 0, ErrOverflow
			}
			return v | uint64(b)<<s, i + 1, nil
		}
		// 10 バイト目に継続ビットがあれば、後に何が来ても uint64 に収まらない。ここで止めるので i は 10 に達せず、
		// シフト量 s は最大 63 に収まる（Go では 64 以上のシフトは 0 になるだけで失敗しないので、止めないと
		// 上位ビットを黙って捨てて壊れた入力を受け入れる）。比較は毎周 1 回で、encoding/binary の i == 10 と同じ回数。
		if i == MaxVarintLen64-1 {
			return 0, 0, ErrOverflow
		}
		v |= uint64(b&0x7F) << s
		s += 7
	}
	// 継続ビットが 1 のまま入力が尽きた（空の入力もここに来る）。
	return 0, 0, ErrTruncated
}

// ZigZagEncode は int64 を、絶対値が小さいほど小さい uint64 に写像する（0→0, -1→1, 1→2, -2→3, ...）。
// 負数をそのまま varint にすると常に 10 バイトになるのを避けるために使う。
func ZigZagEncode(v int64) uint64 {
	// v>>63 は算術シフトで、v が負なら全ビット 1、非負なら 0 になる。
	// 全ビット 1 との XOR はビット反転なので、負数は ^(2v) = -2v-1、非負数は 2v になる。分岐がない。
	return uint64(v<<1) ^ uint64(v>>63)
}

// ZigZagDecode は ZigZagEncode の逆変換。
func ZigZagDecode(u uint64) int64 {
	// 最下位ビットが元の符号。-int64(u&1) は符号ビットが 1 なら全ビット 1（-1）、0 なら 0 になり、
	// u>>1（論理シフト。u は符号なし）との XOR で、エンコード時のビット反転を元に戻す。
	return int64(u>>1) ^ -int64(u&1)
}
