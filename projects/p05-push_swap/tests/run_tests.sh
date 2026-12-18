#!/usr/bin/env bash
# p05-push_swap のテスト。push_swap の出力を checker で検証し、操作の数を目安と比べる。
# 使い方: tests/run_tests.sh <push_swap> <checker>
set -u
ps=$1 checker=$2
pass=0 fail=0
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ok()  { pass=$((pass + 1)); }
ng()  { fail=$((fail + 1)); echo "  FAIL $*"; }

# 1) checker 自体の確認（手で書いた操作列）
[ "$(printf 'sa\n' | $checker 2 1 2>/dev/null)" = OK ] && ok || ng "checker: sa で並ぶ"
[ "$(printf 'pb\npb\nrr\npa\npa\n' | $checker 1 2 3 2>/dev/null)" = KO ] && ok || ng "checker: KO を返す"
[ "$(printf '' | $checker 1 2 3 2>/dev/null)" = OK ] && ok || ng "checker: 操作なしで並んでいる"
printf 'xx\n' | $checker 1 2 >/dev/null 2>&1; [ $? -ne 0 ] && ok || ng "checker: 不正な操作は Error"

# 2) 不正な引数: 標準エラーに "Error" と改行、標準出力は空
for args in "1 a 2" "1 2 1" "2147483648" "-2147483649" "1 +" "''"; do
  out=$(eval "$ps $args" 2>$tmp/err); st=$?
  if [ -z "$out" ] && [ "$(cat $tmp/err)" = Error ] && [ $st -ne 0 ]; then ok; else ng "不正な引数 [$args] → stdout=[$out] stderr=[$(cat $tmp/err)] exit=$st"; fi
done

# 3) 何も出力しない場合: 引数なし、要素 1 つ、すでに並んでいる
for args in "" "42" "1 2 3 4 5" "-5 0 7"; do
  out=$(eval "$ps $args" 2>&1)
  [ -z "$out" ] && ok || ng "並べる必要がない [$args] で出力がある"
done

# 4) ランダムな入力で正しく並ぶか、操作の数（目安）
# 目安は 42 の公開情報からの推定ではなく、この課題の独自の基準（SUBJECT.md）。
check_random() {
  local n=$1 limit=$2 rounds=$3 worst=0
  for r in $(seq 1 "$rounds"); do
    local args
    args=$(shuf -i 0-99999 -n "$n" | awk '{print $1 - 50000}' | tr '\n' ' ')
    local res ops
    res=$($ps $args | $checker $args 2>$tmp/ops)
    ops=$(sed -n 's/ops=//p' $tmp/ops)
    if [ "$res" != OK ]; then ng "n=$n で並ばない（$res）"; return; fi
    [ "${ops:-0}" -gt "$worst" ] && worst=$ops
  done
  if [ "$worst" -le "$limit" ]; then ok; echo "  n=$n: 最大 $worst 回（目安 $limit 回以下）"; else ng "n=$n: 最大 $worst 回（目安 $limit 回以下）"; fi
}
check_random 3 3 20
check_random 5 12 20
check_random 100 700 5
check_random 500 5500 3

echo "p05-push_swap: $pass/$((pass + fail)) checks passed"
[ "$fail" -eq 0 ]
