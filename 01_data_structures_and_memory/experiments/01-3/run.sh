#!/usr/bin/env bash
# 01-3 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-3/run.sh
set -euo pipefail
cd "$(dirname "$0")"

echo "== 環境"; go version; rustc --version

echo; echo "== Go の map の反復順序（2 回実行）"
(cd go/order && go run . && echo -- && go run .)

echo; echo "== 要素数が少ないときの map と slice（Go）"
(cd go/smallmap && go test -run '^$' -bench . -count 3 | grep -E '^Benchmark' | awk '{print $1, $3, $4}' | sort -t/ -k2,2 -k3,3V)

echo; echo "== Investigate: ID ごとの件数の集計（Go）"
(cd go/hashdos && go vet . && go run . fixed)
