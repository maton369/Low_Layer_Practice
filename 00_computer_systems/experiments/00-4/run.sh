#!/usr/bin/env bash
# 00-4 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 00_computer_systems/experiments/00-4/run.sh
# 計測は実行時間の差だけで行う（Docker Desktop の VM ではハードウェアカウンタが使えないため）。
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"; uname -m; nproc; gcc --version | head -1; go version; rustc --version
echo "getconf LEVEL1_DCACHE_LINESIZE=$(getconf LEVEL1_DCACHE_LINESIZE)"

echo; echo "== 構造体の配置: C"
gcc -std=c17 -O2 -o "$out/layout" c/layout.c && "$out/layout"
echo "== 構造体の配置: Go"
(cd go/layout && go run .)
echo "== 構造体の配置: Rust"
rustc -O -o "$out/rlayout" rust/layout.rs && "$out/rlayout"

echo; echo "== 行の順と列の順（Go）"
(cd go/matrix && go run .)

echo; echo "== stride と読み込み時間（C, -O2）"
gcc -std=c17 -O2 -o "$out/stride" c/stride.c && "$out/stride"

echo; echo "== 作業領域の大きさと読み込みの待ち時間（C, -O2, pointer chasing）"
gcc -std=c17 -O2 -o "$out/chase" c/chase.c && "$out/chase"

echo; echo "== Investigate: goroutine ごとのカウンタ（Go）"
(cd go/falseshare && go vet . && go run . -max 8)
