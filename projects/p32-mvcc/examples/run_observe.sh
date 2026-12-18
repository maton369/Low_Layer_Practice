#!/usr/bin/env bash
# docs/mvcc_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p32-mvcc/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
cargo run --quiet --release --example observe
