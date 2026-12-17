#!/usr/bin/env bash
# 01-2 Read の対象を表示する（Go の channel のリングバッファ、Rust の VecDeque）。
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-2/show_sources.sh
set -euo pipefail
f="$(go env GOROOT)/src/runtime/chan.go"
awk '/^type hchan struct/,/^}/' "$f"
grep -n "sendx++\|recvx++\|c.sendx = 0\|c.recvx = 0\|func chanbuf" "$f"
awk '/^func chanbuf/,/^}/' "$f"
r="$(rustc --print sysroot)/lib/rustlib/src/rust/library/alloc/src/collections/vec_deque/mod.rs"
echo "== $r"
grep -n "^pub struct VecDeque" -A 12 "$r"
grep -n "fn wrap_add\|fn to_physical_idx\|fn wrap_index" -A 6 "$r" | head -40
grep -n "pub fn push_back" -A 14 "$r" | head -20
