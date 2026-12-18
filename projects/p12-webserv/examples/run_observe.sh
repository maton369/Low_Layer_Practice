#!/usr/bin/env bash
# docs/webserv_basics.md の観測。サーバーを strace の下で動かし、要求 1 つ分のシステムコールを見る。
# 実行: docker compose run --rm lab bash projects/p12-webserv/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
make -s webserv || exit 1
work=$(mktemp -d)
trap 'kill $pid 2>/dev/null; rm -rf "$work"' EXIT
cp -r tests/site "$work/site" && mkdir -p "$work/site/uploads"
head -c $((8 * 1024 * 1024)) /dev/zero > "$work/site/www/big.bin"
port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
sed "s/@P1@/$port/g; s/@P2@/$((port + 1))/g" tests/site/test.conf.in > "$work/site/test.conf"

# 1 つの実験: strace の下でサーバーを起動し、$1（シェルの命令）を実行して、サーバーを止める
run() {
  strace -f -o "$work/trace" -e trace="$2" ./webserv "$work/site/test.conf" > /dev/null 2>&1 & pid=$!
  for _ in $(seq 1 50); do python3 -c "import socket; socket.create_connection(('127.0.0.1',$port)).close()" 2>/dev/null && break; sleep 0.1; done
  eval "$1"
  # strace ではなく、サーバー本体に SIGTERM を送る（strace に送っても、サーバーは終わらない【観測】）
  sleep 0.3; pkill -TERM -x webserv; wait $pid 2>/dev/null
}

echo "===== 1. パイプライン: 1 回で送った 3 つの要求（accept4 から close まで）"
run "python3 -c \"
import socket, time
s = socket.create_connection(('127.0.0.1', $port))
s.sendall(b'GET /hello.txt HTTP/1.1\r\nHost: a.test\r\n\r\n' * 2 + b'GET /nope HTTP/1.1\r\nHost: a.test\r\nConnection: close\r\n\r\n')
data = b''
while chunk := s.recv(65536): data += chunk
print('応答の数:', data.count(b'HTTP/1.1 '))
\"" "accept4,recvfrom,sendto,epoll_ctl,epoll_pwait,epoll_wait,openat,close"
# 起動の確認の接続を除き、2 つ目の accept4 から後ろを短くして表示する（arm64 には epoll_wait がなく、glibc は epoll_pwait を使う【推測】）
awk '/accept4\(/ && /= [0-9]+$/ {n++} n >= 2' "$work/trace" | sed -E 's/^[0-9]+ +//; s/(".{0,40})[^"]*"(\.\.\.)?/\1…"/g' | grep -v -E 'resumed|unfinished' | sed -E 's|/tmp/[^/]+/site/|…/site/|' | head -24

echo "===== 2. 8 MiB のファイルを速い相手に送る（read と sendto の回数と大きさ）"
run "curl -s -o /dev/null -H 'Host: a.test' http://127.0.0.1:$port/big.bin" "read,sendto"
awk '/^[0-9]+ +read\(/ && /= [0-9]+$/ {r++; rb += $NF} /sendto\(/ && /= [0-9]+$/ {s++; sb += $NF; if ($NF > max) max = $NF} /sendto\(/ && /EAGAIN/ {e++}
     END {printf "read: %d 回、%.0f KiB\nsendto: %d 回（EAGAIN %d 回）、平均 %.0f KiB、最大 %.0f KiB\n", r, rb/1024, s, e, sb/s/1024, max/1024}' "$work/trace"
cat /proc/sys/net/ipv4/tcp_wmem | awk '{printf "net.ipv4.tcp_wmem（送信のバッファ: 最小・既定・最大）: %s %s %s\n", $1, $2, $3}'

echo "===== 3. CGI（POST の本文を子の標準入力に渡す）"
run "curl -s -H 'Host: a.test' --data-binary payload http://127.0.0.1:$port/cgi-bin/echo.py | grep BODY" \
    "pipe2,clone,clone3,execve,write,read,wait4,kill,epoll_ctl,close,dup2,dup3,chdir"
# サーバーの pid（1 行目）と子の pid の行だけ。ld.so と python の起動の read は除く
awk 'NR == 1 {main = $1} {print}' "$work/trace" | grep -E 'pipe2|clone|execve|chdir|dup[23]?\(|wait4|SIGCHLD|write\([0-9]+, "payload|read\([0-9]+, "(Content|REQUEST)' \
  | grep -v -E 'execve\("\./webserv' | sed -E 's/(".{0,40})[^"]*"(\.\.\.)?/\1…"/g; s/\[\{st_mode.*\]/…/' | head -16
