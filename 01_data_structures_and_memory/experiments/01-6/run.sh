#!/usr/bin/env bash
# 01-6 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-6/run.sh
set -uo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"; go version; rustc --version; echo "ulimit -s: $(ulimit -s) KiB"

echo; echo "== Investigate: 依存関係の循環の検査（Go）"
(cd go/deps && go vet . && go run . fixed)

echo; echo "== 再帰の DFS と一本道のグラフ（Rust, -O）"
rustc --edition 2024 -O -o "$out/rec" rust/recursion.rs
for n in 10000 100000 1000000; do
  "$out/rec" "$n" 2>&1 | grep -E "visited|overflow" ; echo "  (exit=${PIPESTATUS[0]})"
done
"$out/rec" 1000000 iterative

echo; echo "== グラフの表現と探索（Rust、exercises/01-6-graph の bench）"
(cd ../../exercises/01-6-graph && cargo run -q --release --bin bench)
