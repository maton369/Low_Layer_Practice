#!/usr/bin/env bash
# 01-4 Read の対象を表示する（Go の slices.Sort の pdqsort、runtime のタイマーのヒープ）。
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-4/show_sources.sh
set -euo pipefail
g="$(go env GOROOT)/src"
f="$g/slices/zsortordered.go"
grep -n "^func \(pdqsortOrdered\|insertionSortOrdered\|heapSortOrdered\|choosePivotOrdered\|breakPatternsOrdered\|partialInsertionSortOrdered\)" "$f"
awk '/^func pdqsortOrdered/,/^}/' "$f"
grep -n "maxInsertion\|ninther\|const (" "$g/slices/sort.go" | head
echo "== runtime のタイマーのヒープ"
grep -n "timerHeapN *=\|4-ary\|heap\b\|func (ts \*timers) siftUp\|func (ts \*timers) siftDown\|timerHeapN" "$g/runtime/time.go" | head -20
awk '/^func \(ts \*timers\) siftUp/,/^}/' "$g/runtime/time.go"
echo "== Rust: slice::sort_by の doc コメント（Panics の節）"
r="$(rustc --print sysroot)/lib/rustlib/src/rust/library"
n=$(grep -n "pub fn sort_by<F>" "$r/alloc/src/slice.rs" | head -1 | cut -d: -f1)
sed -n "$((n - 50)),${n}p" "$r/alloc/src/slice.rs" | grep -E '^ *///' | grep -iE -B1 -A3 'panic|total order|unspecified' | head -24
