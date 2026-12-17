#!/usr/bin/env bash
# 01-7 Read の対象を表示する（Go の runtime のメモリ割り当て）。
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-7/show_sources.sh
set -euo pipefail
g="$(go env GOROOT)/src/runtime"
echo "== malloc.go の先頭コメント（設計の概要）"
sed -n '/^\/\/ Memory allocator./,/^package runtime/p' "$g/malloc.go" | head -80
echo "== 大きさの区分の表: 01-1 の 6656 → 6784 を確かめる"
f=$(grep -rl "class  bytes/obj" "$(go env GOROOT)/src" --include=*.go | head -1)
echo "$f"
grep -n "class  bytes/obj" "$f"
grep -nE "^// +[0-9]+ +(6144|6528|6784|6912) " "$f"
