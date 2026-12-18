#!/usr/bin/env bash
# docs/loop_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p26-event_loop/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
make -s echo_server || exit 1
out=$(mktemp -d)
cc -std=c17 -O1 examples/lt_et.c -o "$out/lt_et" || exit 1

echo "===== 1. レベルトリガとエッジトリガ"
"$out/lt_et"

echo "===== 2. 1 万の接続を張ったままのサーバー"
./echo_server 0 60000 > "$out/server.out" & pid=$!
sleep 0.3
port=$(awk '/listening/ {print $2}' "$out/server.out")
grep -E "^(VmRSS|Threads)" /proc/$pid/status | sed 's/^/接続なし: /'
python3 examples/hold.py "$port" 3 > "$out/hold.out" & holder=$!
for _ in $(seq 1 100); do grep -q holding "$out/hold.out" 2>/dev/null && break; sleep 0.1; done
sleep 0.5
grep -E "^(VmRSS|Threads)" /proc/$pid/status | sed 's/^/接続 1 万: /'
echo "開いている fd の数: $(ls /proc/$pid/fd | wc -l)"
wait $holder
echo "参考: スレッド 1 つの既定のスタックの大きさ（ulimit -s）: $(ulimit -s) KiB"

echo "===== 3. 1 万回の往復のシステムコール（strace -c。サーバーに途中から付く）"
strace -c -p $pid -o "$out/strace.txt" & tracer=$!
sleep 0.5
python3 - "$port" <<'PY'
import socket, sys
s = socket.create_connection(("127.0.0.1", int(sys.argv[1])))
for i in range(10000):
    s.sendall(b"ping\n")
    got = b""
    while len(got) < 5:
        got += s.recv(64)
s.close()
PY
sleep 0.3
kill -INT $tracer; wait $tracer 2>/dev/null
grep -v -E "^strace|^-" "$out/strace.txt"
kill -TERM $pid; wait $pid

echo "===== 4. Redis 7.2.4 の src/ae.c・ae_epoll.c を取得"
mkdir -p /work/labs/oss/redis-7.2.4
for f in ae.c ae_epoll.c; do
  [ -f /work/labs/oss/redis-7.2.4/$f ] || curl -fsSL --max-time 60 "https://raw.githubusercontent.com/redis/redis/7.2.4/src/$f" -o /work/labs/oss/redis-7.2.4/$f
done
wc -l /work/labs/oss/redis-7.2.4/ae.c /work/labs/oss/redis-7.2.4/ae_epoll.c
rm -rf "$out"
