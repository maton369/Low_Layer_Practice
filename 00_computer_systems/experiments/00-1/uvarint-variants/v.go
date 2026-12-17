// 00-1 Investigate: wire.Uvarint が encoding/binary.Uvarint より遅い原因を、違いを 1 つずつ変えた版で切り分ける。
// 実行: go test -run='^$' -bench=. -count=10 | tee /tmp/b.txt && benchstat /tmp/b.txt
//       go build -gcflags=-S . 2>&1 | grep STEXT    # leaf かどうか
// 各版の正しさ（同じ値を返すこと）は v_test.go の TestSameResults で確かめる。
package variants

import "errors"

var errOverflow, errTruncated = errors.New("overflow"), errors.New("truncated")

// base: exercises/00-1-wire/wire.go の Uvarint と同じ。
func base(src []byte) (v uint64, n int, err error) {
	for i, b := range src {
		if i == 10 {
			return 0, 0, errOverflow
		}
		if i == 9 && b > 1 {
			return 0, 0, errOverflow
		}
		v |= uint64(b&0x7F) << (7 * i)
		if b < 0x80 {
			return v, i + 1, nil
		}
	}
	return 0, 0, errTruncated
}

// uintShift: base からシフト量だけを変える（int の 7*i → uint の累積変数）。
func uintShift(src []byte) (v uint64, n int, err error) {
	var s uint
	for i, b := range src {
		if i == 10 {
			return 0, 0, errOverflow
		}
		if i == 9 && b > 1 {
			return 0, 0, errOverflow
		}
		v |= uint64(b&0x7F) << s
		s += 7
		if b < 0x80 {
			return v, i + 1, nil
		}
	}
	return 0, 0, errTruncated
}

// checkLast: base から 10 バイト目の検査の位置だけを変える（毎周 → 終端バイトのときだけ）。
// 10 バイト目に継続ビットが立っている場合は、次の周の i == 10 で ErrOverflow になる（入力が尽きれば ErrTruncated）。
func checkLast(src []byte) (v uint64, n int, err error) {
	for i, b := range src {
		if i == 10 {
			return 0, 0, errOverflow
		}
		if b < 0x80 {
			if i == 9 && b > 1 {
				return 0, 0, errOverflow
			}
			return v | uint64(b)<<(7*i), i + 1, nil
		}
		v |= uint64(b&0x7F) << (7 * i)
	}
	return 0, 0, errTruncated
}

// both: 2 つの変更を両方入れる（error を返す点以外は encoding/binary と同じ構造）。
func both(src []byte) (uint64, int, error) {
	var v uint64
	var s uint
	for i, b := range src {
		if i == 10 {
			return 0, 0, errOverflow
		}
		if b < 0x80 {
			if i == 9 && b > 1 {
				return 0, 0, errOverflow
			}
			return v | uint64(b)<<s, i + 1, nil
		}
		v |= uint64(b&0x7F) << s
		s += 7
	}
	return 0, 0, errTruncated
}
