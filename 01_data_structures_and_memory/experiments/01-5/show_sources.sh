#!/usr/bin/env bash
# 01-5 Read の対象を表示する（Rust の BTreeMap のノード）。
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-5/show_sources.sh
set -euo pipefail
r="$(rustc --print sysroot)/lib/rustlib/src/rust/library/alloc/src/collections/btree"
ls "$r"
sed -n 1,40p "$r/node.rs" | grep -E '^//' | head -40
grep -n "const B: usize\|pub const CAPACITY\|const MIN_LEN_AFTER_SPLIT\|pub const MIN_LEN" "$r"/*.rs
awk '/^struct LeafNode</,/^}/' "$r/node.rs"
awk '/^struct InternalNode</,/^}/' "$r/node.rs"
grep -n "fn search_node\|fn search_tree\|fn find_key_index" -A 14 "$r/search.rs" | sed -n '/fn find_key_index/,/^[0-9]*-    }$/p' | head -30
