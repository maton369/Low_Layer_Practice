#!/usr/bin/env bash
# 01-3 Read の対象を表示する（Go の Swiss Table の map、internal/runtime/maps）。
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-3/show_sources.sh
set -euo pipefail
d="$(go env GOROOT)/src/internal/runtime/maps"
ls "$d"
echo "== map.go の先頭コメント"
awk 'NR<=200' "$d/map.go" | sed -n '/^\/\/ Package maps/,/^package maps/p'
echo "== group.go: 制御バイトと一致の検索"
grep -n "ctrlEmpty\|ctrlDeleted\|func (g ctrlGroup) matchH2\|func ctrlGroupMatchH2\|bitsetLSB\|func h1\|func h2\|maxAvgGroupLoad" "$d"/*.go | grep -v _test | head -30
awk '/^func ctrlGroupMatchH2/,/^}/' "$d/group.go"
