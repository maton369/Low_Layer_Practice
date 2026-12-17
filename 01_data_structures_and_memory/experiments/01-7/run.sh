#!/usr/bin/env bash
# 01-7 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-7/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cc() { gcc -std=c17 -O2 -o "$out/$1" "c/$1.c"; }

echo "== 環境"; gcc --version | sed -n 1p; ldd --version | sed -n 1p; getconf PAGESIZE

echo; echo "== malloc のブロックの大きさと間隔"
cc chunks && "$out/chunks"

echo; echo "== 大きな確保はヒープか mmap か（01-1 の realloc の謎）"
cc threshold && "$out/threshold"
echo "-- システムコール"
strace -f -e trace=mmap,munmap,brk,mremap "$out/threshold" 2>&1 >/dev/null | grep -vE 'ld\.so|libc|PROT_READ\|PROT_EXEC|/etc|^\+\+\+|MAP_DENYWRITE' | grep -E '^(mmap|munmap|brk|mremap)\(' | tail -8

echo; echo "== malloc/free とアリーナ"
cc arena_vs_malloc && "$out/arena_vs_malloc"

echo; echo "== Investigate: 大半を解放しても RSS が下がらない"
cc fragment
for m in 0 1 2 3; do echo "-- mode=$m"; "$out/fragment" "$m"; done
