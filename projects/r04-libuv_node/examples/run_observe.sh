#!/usr/bin/env bash
# r04 の観測。lab のコンテナの中で動かす（strace のため SYS_PTRACE が要る。lab にはある）。
#   docker compose run --rm lab bash /work/projects/r04-libuv_node/examples/run_observe.sh
#
# 読む順番
#   前: docs/libuv_node.md
#   使う: examples/observe.js
#
# 【環境】Node.js v22.24.0（libuv 1.51.0）。手元の node:22-slim のイメージから、node の実行ファイルだけを
#   labs/node22/node に写して使う（イメージは取得しない。写し方は下）:
#     cid=$(docker create node:22-slim); docker cp $cid:/usr/local/bin/node labs/node22/node; docker rm $cid
set -eu
here=$(cd "$(dirname "$0")" && pwd)
node=${NODE:-/work/labs/node22/node}
[ -x "$node" ] || { echo "node が無い: $node（上の写し方を参照）"; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
echo "node: $("$node" -p 'process.version + " uv " + process.versions.uv')"

echo
echo "== 1. 動く順（3 回） =="
for i in 1 2 3; do echo "-- $i"; "$node" "$here/observe.js" order; done

echo
echo "== 2. fs.readFile: どのスレッドが open・fstat・pread するか =="
head -c 1048576 /dev/urandom > "$work/data.bin"
# -y: fd にファイルの名前を添える（複数のスレッドの行が「unfinished」に分かれても、名前で選べる）
strace -f -y -qq -e trace=openat,statx,fstat,newfstatat,pread64,read,close,epoll_pwait,epoll_wait,io_uring_enter \
  -o "$work/rf.trace" "$node" "$here/observe.js" readfile "$work/data.bin" | tee "$work/rf.out"
main=$(grep -oE 'main pid [0-9]+' "$work/rf.out" | grep -oE '[0-9]+$')
tag() { sed -E "s/^$main +/[main] /; s/^([0-9]+) +/[tid \1] /"; }
grep -F "data.bin" "$work/rf.trace" | grep -v resumed | tag | cut -c1-120 | head -8
echo "メインのスレッドの epoll の待ち: $(grep -cE "^$main +epoll_p?wait" "$work/rf.trace") 回"

echo
echo "== 3. http.createServer: listen と accept と epoll =="
strace -f -qq -e trace=socket,bind,listen,accept4,connect,epoll_ctl,epoll_pwait,epoll_wait,io_uring_enter \
  -o "$work/http.trace" "$node" "$here/observe.js" http | tee "$work/http.out"
main=$(grep -oE 'main pid [0-9]+' "$work/http.out" | grep -oE '[0-9]+$')
grep -E "socket\(AF_INET|bind\(|listen\(|accept4\(|connect\(" "$work/http.trace" | tag | cut -c1-120 | head -12
echo "epoll_ctl: $(grep -c epoll_ctl "$work/http.trace") 回、io_uring_enter: $(grep -c io_uring_enter "$work/http.trace") 回、メインのスレッドの epoll の待ち: $(grep -cE "^$main +epoll_p?wait" "$work/http.trace") 回"
echo "メイン以外のスレッドのネットワークのシステムコール: $(grep -E 'socket\(|bind\(|listen\(|accept4\(|connect\(' "$work/http.trace" | grep -vcE "^$main ") 行"

echo
echo "== 4. 背圧 =="
"$node" "$here/observe.js" backpressure
