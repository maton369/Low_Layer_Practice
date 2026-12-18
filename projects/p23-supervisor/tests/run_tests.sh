#!/usr/bin/env bash
# p23-supervisor のテスト。テスト用の子（tests/helpers/）を監視役の下で動かし、標準エラーの記録・終了コード・時間を確かめる。
# 使い方: tests/run_tests.sh <supervisor> <helpers のあるディレクトリ>
set -u
sup=$1 helpers=$2
work=$(mktemp -d)
pass=0 fail=0
trap 'rm -rf "$work"' EXIT

ok()   { pass=$((pass + 1)); echo "  OK   $1"; }
ng()   { fail=$((fail + 1)); echo "  FAIL $1"; sed 's/^/    | /' "$work/err" 2>/dev/null | head -12; }
count() { grep -c -- "$1" "$work/err"; }
now_ms() { echo $(( $(date +%s%N) / 1000000 )); }

# start_bg <引数…>: 監視役をバックグラウンドで起動し、spid に PID を入れる。見張りを付け、10 秒で終わらなければ
# SIGKILL する（監視役の誤りでテストが止まらないように）。wait_bg で終わりを待ち、st に終了コードを入れる。
start_bg() {
  "$sup" "$@" 2> "$work/err" & spid=$!
  ( sleep 10; kill -KILL "$spid" 2>/dev/null ) & watchdog=$!
}
wait_bg() {
  wait "$spid"; st=$?
  kill "$watchdog" 2>/dev/null; wait "$watchdog" 2>/dev/null
}

# 1. on-failure: 失敗し続ける子は 1 + 3 回起動され、あきらめる。終了コードは子の 3
timeout -k 2 10 "$sup" -r on-failure -n 3 -d 10 -- "$helpers/fail" 3 2> "$work/err"; st=$?
if [ "$st" -eq 3 ] && [ "$(count 'start pid=')" -eq 4 ] && [ "$(count 'restart ')" -eq 3 ] && [ "$(count 'giving up after 3 restarts')" -eq 1 ]; then
  ok "on-failure: 4 回起動してあきらめる（exit=$st）"; else ng "on-failure: 4 回起動してあきらめる（exit=$st）"; fi

# 2. on-failure: 成功した子は再起動しない
timeout -k 2 10 "$sup" -r on-failure -n 3 -d 10 -- "$helpers/fail" 0 2> "$work/err"; st=$?
if [ "$st" -eq 0 ] && [ "$(count 'start pid=')" -eq 1 ] && [ "$(count 'exit pid=.* code=0')" -eq 1 ]; then
  ok "on-failure: 成功したら再起動しない"; else ng "on-failure: 成功したら再起動しない（exit=$st）"; fi

# 3. always: 成功しても再起動する（1 + 2 回）
timeout -k 2 10 "$sup" -r always -n 2 -d 10 -- "$helpers/fail" 0 2> "$work/err"; st=$?
if [ "$st" -eq 0 ] && [ "$(count 'start pid=')" -eq 3 ]; then
  ok "always: 成功しても再起動する"; else ng "always: 成功しても再起動する（exit=$st）"; fi

# 4. no: 1 回だけ
timeout -k 2 10 "$sup" -r no -- "$helpers/fail" 5 2> "$work/err"; st=$?
if [ "$st" -eq 5 ] && [ "$(count 'start pid=')" -eq 1 ] && [ "$(count 'restart ')" -eq 0 ]; then
  ok "no: 再起動しない（exit=$st）"; else ng "no: 再起動しない（exit=$st）"; fi

# 5. exec できないコマンドは 127 で終わる子として扱う
timeout -k 2 10 "$sup" -r no -- /nonexistent/command 2> "$work/err"; st=$?
if [ "$st" -eq 127 ]; then ok "exec の失敗は 127"; else ng "exec の失敗は 127（exit=$st）"; fi

# 6. 止める: SIGTERM で子（sleep）が終わり、監視役もすぐ終わる。終了コードは 128 + 15
start_bg -r always -t 5000 -- sleep 30
sleep 0.3; start=$(now_ms); kill -TERM "$spid"; wait_bg; ms=$(( $(now_ms) - start ))
if [ "$st" -eq 143 ] && [ "$ms" -lt 1000 ] && [ "$(count 'SIGTERM sent')" -eq 1 ] && [ "$(count 'SIGKILL sent')" -eq 0 ] && [ "$(count 'start pid=')" -eq 1 ]; then
  ok "SIGTERM で止める（${ms} ms、exit=$st、再起動しない）"; else ng "SIGTERM で止める（${ms} ms、exit=$st）"; fi

# 7. 止める: SIGTERM を無視する子には、期限（500 ms）の後に SIGKILL。終了コードは 128 + 9
start_bg -r always -t 500 -- "$helpers/ignore_term" 30
sleep 0.3; start=$(now_ms); kill -TERM "$spid"; wait_bg; ms=$(( $(now_ms) - start ))
if [ "$st" -eq 137 ] && [ "$ms" -ge 450 ] && [ "$ms" -lt 2000 ] && [ "$(count 'SIGKILL sent')" -eq 1 ]; then
  ok "期限の後に SIGKILL（${ms} ms、exit=$st）"; else ng "期限の後に SIGKILL（${ms} ms、exit=$st）"; fi

# 8. プロセスグループ: 子のシェルが起動した孫（sleep）にも SIGTERM が届く
start_bg -r no -t 3000 -- sh -c 'sleep 30 & echo $! > '"$work"'/grandchild; wait'
for _ in $(seq 1 30); do [ -s "$work/grandchild" ] && break; sleep 0.1; done
gpid=$(cat "$work/grandchild" 2>/dev/null)
kill -TERM "$spid"; wait_bg
sleep 0.2
# 孫は SIGTERM で終わるが、親の sh も同時に終わると、孫はコンテナの PID 1 の子になり、回収されるまでゾンビで残る
# ことがある。kill -0 はゾンビにも成功するので、/proc の状態を読み、「ない」か「Z」なら終わったと見なす。
gstate=$(sed 's/.*) //' "/proc/$gpid/stat" 2>/dev/null | cut -d' ' -f1)
if [ -n "$gpid" ] && { [ -z "$gstate" ] || [ "$gstate" = "Z" ]; }; then ok "孫にも SIGTERM が届く"; else ng "孫にも SIGTERM が届く（孫 $gpid が残った）"; kill -KILL "$gpid" 2>/dev/null; fi

# 9. fd の上限: -f 16 なら 0・1・2 の後に 13 個まで
timeout -k 2 10 "$sup" -r no -f 16 -- "$helpers/fdhog" > "$work/out" 2> "$work/err"; st=$?
if [ "$(cat "$work/out")" = "opened=13" ]; then ok "-f 16 で 13 個まで開ける"; else ng "-f 16 で 13 個まで開ける（$(cat "$work/out")）"; fi

# zombies <親の pid>: その子のうち、ゾンビ（状態 Z）の数
zombies() {
  local parent=$1 n=0 f fields
  for f in /proc/[0-9]*/stat; do
    # /proc/<pid>/stat は「pid (名前) 状態 ppid …」。名前に空白があってもよいように、最後の ") " の後から読む
    fields=$(sed 's/.*) //' "$f" 2>/dev/null) || continue
    set -- $fields
    if [ "${2:-}" = "$parent" ] && [ "${1:-}" = "Z" ]; then n=$((n + 1)); fi
  done
  echo "$n"
}

# 10. ゾンビ: 再起動の待ち（1000 ms）の間に、終わった子がゾンビで残っていない
start_bg -r always -n 5 -d 1000 -- "$helpers/fail" 0
sleep 0.4
z=$(zombies "$spid")
kill -TERM "$spid"; wait_bg
if [ "$z" -eq 0 ] && [ "$(count 'exit pid=')" -ge 1 ]; then ok "再起動の待ちの間にゾンビがない"; else ng "再起動の待ちの間にゾンビがない（ゾンビ $z 個）"; fi

# 11. -s: 子が残した孫（親が先に終わった sleep 0.2）を回収する
start_bg -s -r no -- sh -c '(sleep 0.2 &); sleep 1'
sleep 0.6
z=$(zombies "$spid")
wait_bg
if [ "$z" -eq 0 ] && [ "$(count 'reaped orphan pid=')" -ge 1 ]; then ok "-s で孫を回収する"; else ng "-s で孫を回収する（ゾンビ $z 個）"; fi

# 12. 引数の誤り
"$sup" -r no > /dev/null 2>&1; [ $? -ne 0 ] && ok "コマンドなしは失敗" || { echo "" > "$work/err"; ng "コマンドなしは失敗"; }
"$sup" -r sometimes -- true > /dev/null 2>&1; [ $? -ne 0 ] && ok "不正な方針は失敗" || { echo "" > "$work/err"; ng "不正な方針は失敗"; }

echo "p23-supervisor: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
