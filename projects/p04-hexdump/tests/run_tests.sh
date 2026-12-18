#!/usr/bin/env bash
# p04-hexdump のテスト。同じ入力で、対象のプログラムとシステムの `hexdump -C` の出力・終了コードを比べる。
# 使い方: tests/run_tests.sh <テストするプログラム>
set -u
prog=$1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
pass=0 fail=0

# compare <名前> <引数...>: 標準出力と終了コードを比べる（標準エラーは内容が実装ごとに違うので比べない）。
compare() {
  local name=$1; shift
  "$prog" "$@" > "$work/got" 2> "$work/got_err"; local gs=$?
  hexdump -C "$@" > "$work/want" 2> /dev/null; local ws=$?
  if cmp -s "$work/got" "$work/want" && [ "$gs" = "$ws" ]; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    echo "  FAIL $name (exit got=$gs want=$ws)"
    diff "$work/want" "$work/got" | head -8 | sed 's/^/    /'
  fi
}
# 標準入力から読む場合
compare_stdin() {
  local name=$1 file=$2
  "$prog" < "$file" > "$work/got" 2>/dev/null; local gs=$?
  hexdump -C < "$file" > "$work/want"; local ws=$?
  if cmp -s "$work/got" "$work/want" && [ "$gs" = "$ws" ]; then pass=$((pass + 1)); else
    fail=$((fail + 1)); echo "  FAIL $name (stdin)"; diff "$work/want" "$work/got" | head -8 | sed 's/^/    /'; fi
}

: > "$work/empty"
printf 'A' > "$work/one"
printf '0123456789abcdef' > "$work/sixteen"
printf '0123456789abcdefg' > "$work/seventeen"
printf 'hello\n\tworld\x00\x7f\x80\xff' > "$work/ctrl"
head -c 4096 /dev/zero > "$work/zeros"                      # 同じ行の繰り返し → "*"
{ head -c 64 /dev/zero; printf 'X'; head -c 64 /dev/zero; } > "$work/zeros_gap"  # 繰り返しの途中に違う行
head -c 100000 /dev/urandom > "$work/random"
{ printf 'abcd%.0s' $(seq 1 8); printf 'abcd%.0s' $(seq 1 8); printf 'tail'; } > "$work/repeat_text"

compare "空のファイル" "$work/empty"
compare "1 バイト" "$work/one"
compare "16 バイトちょうど" "$work/sixteen"
compare "17 バイト" "$work/seventeen"
compare "制御文字と 0x80 以上" "$work/ctrl"
compare "ゼロだけ（繰り返しの省略）" "$work/zeros"
compare "繰り返しの途中に違う行" "$work/zeros_gap"
compare "同じ 16 バイトの繰り返しと末尾" "$work/repeat_text"
compare "ランダムな 10 万バイト" "$work/random"
compare "複数のファイルは連結して 1 つのダンプ" "$work/sixteen" "$work/seventeen" "$work/one"
compare "ファイルの境界をまたぐ繰り返し" "$work/zeros" "$work/zeros"
compare "存在しないファイル" "$work/nonexistent"
compare "存在しないファイルと存在するファイル" "$work/nonexistent" "$work/one"
compare_stdin "標準入力" "$work/ctrl"
compare_stdin "標準入力（空）" "$work/empty"

echo "p04-hexdump: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
