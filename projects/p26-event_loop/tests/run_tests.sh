#!/usr/bin/env bash
# p26-event_loop のテスト。ループの単体テストと、エコーサーバーを 2 つ起動して tests/clients.py で確かめる。
# 使い方: tests/run_tests.sh <test_loop> <echo_server>
set -u
test_loop=$1 server=$2
here=$(dirname "$(realpath "$0")")
work=$(mktemp -d)
status=0
trap 'kill $main_pid $idle_pid 2>/dev/null; rm -rf "$work"' EXIT

echo "--- ループの単体テスト"
timeout -k 2 30 "$test_loop" || status=1

echo "--- エコーサーバー"
# port 0: カーネルに空いている番号を選ばせ、サーバーが "listening <port>" と書く
"$server" 0 10000 > "$work/main.out" 2> "$work/main.err" & main_pid=$!
"$server" 0 500 > "$work/idle.out" 2> "$work/idle.err" & idle_pid=$!
for _ in $(seq 1 50); do grep -q listening "$work/main.out" "$work/idle.out" 2>/dev/null && [ -s "$work/idle.out" ] && break; sleep 0.1; done
main_port=$(awk '/listening/ {print $2}' "$work/main.out")
idle_port=$(awk '/listening/ {print $2}' "$work/idle.out")
if [ -z "$main_port" ] || [ -z "$idle_port" ]; then echo "  FAIL サーバーが起動しない"; cat "$work/main.err"; exit 1; fi
timeout -k 2 120 python3 "$here/clients.py" "$main_port" "$main_pid" "$idle_port" || status=1

# SIGTERM で、全部を片付けて 0 で終わる（ASan のリーク検出も、このとき動く）
kill -TERM $main_pid $idle_pid
wait $main_pid; main_st=$?
wait $idle_pid; idle_st=$?
if [ "$main_st" -eq 0 ] && [ "$idle_st" -eq 0 ] && ! grep -q -E "ERROR|LeakSanitizer" "$work/main.err" "$work/idle.err"; then
  echo "  OK   SIGTERM で片付けて 0 で終わる（ASan・LeakSanitizer の報告なし）"
else
  echo "  FAIL SIGTERM での終わり方（$main_st・$idle_st）"; head -20 "$work/main.err" "$work/idle.err"; status=1
fi
[ "$status" -eq 0 ] && echo "p26-event_loop: all passed" || echo "p26-event_loop: FAILED"
exit $status
