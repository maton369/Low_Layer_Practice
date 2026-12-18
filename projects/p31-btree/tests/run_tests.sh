#!/usr/bin/env bash
# p31-btree のテスト: clippy と cargo test（tests/prop.rs）。
# 使い方: tests/run_tests.sh（p31-btree の中で。make test から）
set -u
cd "$(dirname "$0")/.." || exit 1
status=0
echo "--- cargo clippy -- -D warnings（examples は添字を許す: 観測のための短い計算）"
cargo clippy --quiet --lib --tests -- -D warnings || status=1
cargo clippy --quiet --examples -- -D warnings -A clippy::indexing_slicing || status=1
echo "--- cargo test"
log=$(mktemp)
if cargo test --quiet --release > "$log" 2>&1; then
  grep -E "^test result: ok\. [1-9]" "$log"
else
  grep -E "panicked|FAILED|failed|error" "$log" | head -10; echo "  FAIL cargo test"; status=1
fi
rm -f "$log"
[ "$status" -eq 0 ] && echo "p31-btree: all passed" || echo "p31-btree: FAILED"
exit $status
