#!/usr/bin/env bash
# docs/btree_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p31-btree/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
cargo run --quiet --release --example observe
