#!/usr/bin/env bash
# 01-2 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-2/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"; gcc --version | head -1; go version; rustc --version

echo; echo "== 配列と連結リストの走査（C, -O2）"
gcc -std=c17 -O2 -o "$out/traverse" c/traverse.c && "$out/traverse"

echo; echo "== キュー: Vec::remove(0) と VecDeque（Rust, -O）"
rustc -O -o "$out/queue" rust/queue.rs && "$out/queue"

echo; echo "== Investigate: ワーカーのキュー（Go）"
(cd go/retention && go vet . && go run . && go run . fixed)
