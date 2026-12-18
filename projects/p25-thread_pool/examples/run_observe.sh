#!/usr/bin/env bash
# docs/pool_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p25-thread_pool/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
out=$(mktemp -d)
cc -std=c17 -O2 -pthread -Iinclude src/thread_pool.c examples/bench.c -o "$out/bench" || exit 1
echo "===== 1. 仕事ごとにスレッドを作る vs プール（2 万個の小さな仕事、3 回）"
for i in 1 2 3; do "$out/bench" spawn 20000; "$out/bench" pool 20000; done
echo "===== 2. 背圧: 速く投入し、遅く処理する（20 万個 × 1 KiB の荷物）"
"$out/bench" backpressure 16
"$out/bench" backpressure 2000000
echo "===== 3. 仕事 2 万個で、futex のシステムコールは何回か（strace -f -c）"
strace -f -c -e trace=futex "$out/bench" futex 20000 2>&1 | grep -E "futex|calls|^-" | head -4
echo "===== 4. libuv 1.48.0 の src/threadpool.c を取得"
mkdir -p /work/labs/oss/libuv-1.48.0
[ -f /work/labs/oss/libuv-1.48.0/threadpool.c ] || curl -fsSL --max-time 60 https://raw.githubusercontent.com/libuv/libuv/v1.48.0/src/threadpool.c -o /work/labs/oss/libuv-1.48.0/threadpool.c
wc -l /work/labs/oss/libuv-1.48.0/threadpool.c
rm -rf "$out"
