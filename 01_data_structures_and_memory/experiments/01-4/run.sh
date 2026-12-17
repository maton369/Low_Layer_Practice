#!/usr/bin/env bash
# 01-4 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-4/run.sh
set -uo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"; go version; rustc --version
grep -n "timerHeapN *=" "$(go env GOROOT)/src/runtime/time.go"

echo; echo "== 入力の並び方とソートの速さ（Rust, -O）"
rustc --edition 2024 -O -o "$out/sorts" rust/sorts.rs && "$out/sorts"

echo; echo "== 二分探索と map（Go）"
(cd go/search && go run .)

echo; echo "== Investigate: ランキング（Go）"
(cd go/nansort && go vet . && go run . fixed)

echo; echo "== Investigate の比較: Rust"
rustc --edition 2024 -O -o "$out/nan" rust/nan_sort.rs
for n in 20 1000 100000; do
  for m in unwrap equal total; do "$out/nan" "$m" "$n" 2>&1 | grep -vE '^note:|RUST_BACKTRACE|^$'; done
done
