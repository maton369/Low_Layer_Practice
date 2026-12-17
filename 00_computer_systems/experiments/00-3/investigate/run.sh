#!/usr/bin/env bash
# 00-3 Investigate: 長い入力で異常終了する原因を、gdb と逆アセンブルで調べる。
#   docker compose run --rm lab bash 00_computer_systems/experiments/00-3/investigate/run.sh
set -uo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
long=$(printf 'A%.0s' {1..40})
fn() { awk -v re="<($1)>:" '$0 ~ re {p=1} p && /^$/ {p=0} p'; }
run() { "$@" 2>&1; echo "  (exit=$?)"; }

# Ubuntu の gcc は既定で _FORTIFY_SOURCE とスタックプロテクタを有効にする（5 で確かめる）。
# 防御がない場合に何が起きるかを見るため、1〜4 では両方を外す。
nodef="-U_FORTIFY_SOURCE -fno-stack-protector"

echo "== 1. 症状（gcc -O1、防御なし: $nodef）"
gcc -O1 -g $nodef -o "$out/vuln" overflow.c
echo "-- 短い入力"; run "$out/vuln" bob
echo "-- 40 文字"; run "$out/vuln" "$long"
echo "-- 40 文字、stdout を行バッファにして実行（stdbuf -oL）"; run stdbuf -oL "$out/vuln" "$long"

echo; echo "== 2. gdb: 異常終了した時点のレジスタ"
gdb -q -batch -ex run -ex 'info registers pc x30 x29 sp' -ex bt --args "$out/vuln" "$long" 2>&1 \
  | grep -v '^\[\|^Using\|libthread\|^warning\|^Download'

echo; echo "== 3. gdb: copy_name の strcpy 直後、buf と保存された [x29, x30] の位置"
gdb -q -batch \
  -ex 'break copy_name' -ex run -ex next -ex next \
  -ex 'printf "sp=%p  buf(x19)=%p\n", $sp, $x19' \
  -ex 'x/10gx $sp' \
  --args "$out/vuln" "$long" 2>&1 | grep -v '^\[\|^Using\|libthread\|^warning\|^Download\|^Breakpoint 1 at'

echo; echo "== 3b. gdb: handle の ret の直前（ldp で x29・x30 を読み戻した後）"
gdb -q -batch \
  -ex 'break *(handle+28)' -ex run -ex 'x/i $pc' -ex 'info registers x29 x30' \
  --args "$out/vuln" "$long" 2>&1 | grep -v '^\[\|^Using\|libthread\|^warning\|^Download\|^Breakpoint 1 at'

echo; echo "== 4. 逆アセンブル（フレームの配置）"
objdump -d --no-show-raw-insn "$out/vuln" | fn 'copy_name|handle'

echo; echo "== 5. 検出: Ubuntu の gcc の既定"
echo "-- 既定で定義されるマクロと有効なオプション"
gcc -O1 -dM -E -x c /dev/null | grep FORTIFY || echo "(_FORTIFY_SOURCE なし)"
gcc -O1 -Q --help=common 2>/dev/null | grep -E 'fstack-protector(-strong)? ' | tr -s ' '
echo "-- 既定（_FORTIFY_SOURCE あり）"
gcc -O1 -g -o "$out/default" overflow.c
run "$out/default" "$long"
echo "-- _FORTIFY_SOURCE を外し、スタックプロテクタだけ"
gcc -O1 -g -U_FORTIFY_SOURCE -o "$out/ssp" overflow.c
run "$out/ssp" "$long"
objdump -d --no-show-raw-insn "$out/ssp" | fn copy_name

echo; echo "== 6. 検出: AddressSanitizer"
gcc -O1 -g $nodef -fsanitize=address -fno-omit-frame-pointer -o "$out/asan" overflow.c
run "$out/asan" "$long" | grep -E 'ERROR|WRITE|#[0-4] |is located|\[[0-9]+, [0-9]+\)|exit='

echo; echo "== 7. 修正版"
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o "$out/fixed" fixed.c
echo "-- 40 文字"; run "$out/fixed" "$long"
echo "-- 15 文字"; run "$out/fixed" AAAAAAAAAAAAAAA
