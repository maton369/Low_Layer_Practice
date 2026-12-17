#!/usr/bin/env bash
# 01-1 Read の対象を表示する（Go の nextslicecap、Rust の RawVec::grow_amortized）。
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-1/show_sources.sh
set -euo pipefail
f="$(go env GOROOT)/src/runtime/slice.go"
grep -n "^func growslice\|^func nextslicecap" "$f"
awk '/^func nextslicecap/,/^}/' "$f"
grep -n "roundupsize" "$f" | head -5
r="$(rustc --print sysroot)/lib/rustlib/src/rust/library/alloc/src/raw_vec/mod.rs"
echo "== $r"
grep -n "fn grow_amortized" -A 28 "$r"
grep -n "const MIN_NON_ZERO_CAP" -B 6 -A 8 "$r"
grep -n "const fn min_non_zero_cap" -A 12 "$r"
