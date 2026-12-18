#!/usr/bin/env bash
# docs/lock_basics.md の観測（Linux 側。xv6 の解答は含まない）。
# 実行: docker compose run --rm lab bash projects/p24-xv6_lock/examples/run_observe.sh
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
cc -std=c17 -O2 -pthread contention.c -o "$out/contention" && cc -std=c17 -O2 -pthread rwlock_starve.c -o "$out/starve" || exit 1
echo "===== 0. CPU の数: $(nproc)"
echo "===== 1. 取り合いの重さ（4 スレッド × 200 万回、3 回）"
for i in 1 2 3; do echo "--- 回 $i"; "$out/contention"; done
echo "===== 2. 読み書きロックで、書く人は待たされるか"
"$out/starve"
echo "===== 3. Linux のページの割り当ても CPU ごとのリストを持つ（/proc/zoneinfo の pagesets、最初の 2 CPU）"
awk '/^Node/ {zone = $0} /pagesets/ {show = 1; n = 0} show && /cpu:/ {n++} show && n <= 2 && /cpu:|count:|high:|batch:/ {print zone " | " $0} /^Node/ && show && n > 2 {show = 0}' /proc/zoneinfo | head -12
rm -rf "$out"
