#!/usr/bin/env bash
# 01-5 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-5/run.sh
set -euo pipefail
cd "$(dirname "$0")"

echo "== 環境"; go version; rustc --version

echo; echo "== Investigate: 注文 ID の索引（Go）"
(cd go/bst && go vet . && go run . fixed)

echo; echo "== AVL・BTreeMap・HashMap・ソート済み Vec の比較（Rust、exercises/01-5-avl の bench）"
(cd ../../exercises/01-5-avl && cargo run -q --release --bin bench)
