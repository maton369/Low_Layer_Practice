#!/usr/bin/env bash
# p08-minitalk のテスト。サーバーを起動して PID を読み、クライアントで送った文字列がそのまま表示されるかを確かめる。
# 使い方: tests/run_tests.sh <server> <client>
set -u
server=$1 client=$2
work=$(mktemp -d)
pass=0 fail=0
"$server" > "$work/out" 2> "$work/err" &
spid=$!
trap 'kill $spid 2>/dev/null; rm -rf "$work"' EXIT

# サーバーは起動直後に自分の PID を 1 行目に書く
for _ in $(seq 1 50); do [ -s "$work/out" ] && break; sleep 0.1; done
pid=$(head -n 1 "$work/out" | tr -dc 0-9)
if [ "$pid" != "$spid" ]; then echo "  FAIL サーバーが PID を表示しない（got=[$pid] want=$spid）"; echo "p08-minitalk: 0/1 cases passed"; exit 1; fi

# send <名前> <文字列> <制限秒>: クライアントが成功で終わり、サーバーの出力に「文字列 + 改行」が追加されること
send() {
  local name=$1 msg=$2 limit=$3
  local before
  before=$(wc -c < "$work/out")
  local start=$(date +%s%N)
  timeout "$limit" "$client" "$pid" "$msg"; local st=$?
  local ms=$(( ($(date +%s%N) - start) / 1000000 ))
  sleep 0.2
  tail -c +$((before + 1)) "$work/out" > "$work/new"
  printf '%s\n' "$msg" > "$work/want"
  if [ "$st" -eq 0 ] && cmp -s "$work/new" "$work/want"; then
    pass=$((pass + 1)); echo "  OK   $name（${#msg} 文字、${ms} ms）"
  else
    fail=$((fail + 1)); echo "  FAIL $name（exit=$st、${ms} ms）"; head -c 200 "$work/new" | od -c | head -3 | sed 's/^/    /'
  fi
}

send "短い ASCII" "hello" 5
send "空の文字列" "" 5
send "記号と空白" "a b,c.d!e?f" 5
send "UTF-8（日本語と絵文字）" "こんにちは、世界 🌏" 5
send "1000 文字" "$(head -c 1000 /dev/zero | tr '\0' 'x')" 10
send "連続して 2 回目" "second message" 5
send "1 万文字" "$(head -c 10000 /dev/urandom | base64 -w0 | head -c 10000)" 30

# 不正な引数
"$client" > /dev/null 2>&1; [ $? -ne 0 ] && pass=$((pass + 1)) || { fail=$((fail + 1)); echo "  FAIL 引数なしで成功した"; }
"$client" abc "x" > /dev/null 2>&1; [ $? -ne 0 ] && pass=$((pass + 1)) || { fail=$((fail + 1)); echo "  FAIL 不正な PID で成功した"; }

kill -0 "$spid" 2>/dev/null && pass=$((pass + 1)) || { fail=$((fail + 1)); echo "  FAIL サーバーが終了した（ずっと動き続けること）"; }
echo "p08-minitalk: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
