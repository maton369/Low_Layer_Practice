#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p31-btree の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mutant() {
  local name=$1 file=$2 from=$3 to=$4
  rm -rf "$work/p"; mkdir -p "$work/p"; cp -r Cargo.toml src tests examples "$work/p/"
  python3 - "$work/p/src/$file" "$from" "$to" <<'PY'
import sys
path, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path).read()
assert text.count(old) == 1, old
open(path, "w").write(text.replace(old, new))
PY
  [ $? -eq 0 ] || { echo "  ??   $name: 置き換える文字列が見つからない"; return; }
  if (cd "$work/p" && CARGO_TARGET_DIR="$work/target" timeout -k 5 300 tests/run_tests.sh > "$work/log" 2>&1); then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -m1 -E 'panicked at|FAIL|error' "$work/log" | sed 's/^ *//' | cut -c1-90)"
  fi
}
mutant "子を選ぶとき、仕切りと同じキーを左へ送る（lower bound）" btree.rs \
  "keys.partition_point(|&k| k <= key)" "keys.partition_point(|&k| k < key)"
mutant "葉を分けたとき、左の next を右につながない" btree.rs \
  "                        next: right," "                        next,"
mutant "右の葉から借りたとき、仕切りを直さない" btree.rs \
  "                    lv.push(rv.remove(0));
                    *keys.get_mut(sep_i).ok_or_else(|| corrupt(\"separator\"))? =
                        *rk.first().ok_or_else(|| corrupt(\"borrow\"))?;" "                    lv.push(rv.remove(0));"
mutant "使わなくなったページを、空きの鎖につながない（まとめた節・root のページが失われる）" btree.rs \
  "        self.meta.free_head = id;" ""
mutant "root が空になっても、1 段低くしない" btree.rs \
  "            && keys.is_empty()" "            && keys.is_empty() && false"
mutant "追い出すとき、dirty な枠を書き戻さない" pool.rs \
  "                    .write_all_at(&old.data[..], u64::from(old.id) * PAGE_SIZE as u64)?;" "                    .sync_data()?;"
mutant "当たりのとき、使った時刻を記録しない（LRU が FIFO になる）" pool.rs \
  "        if let Some(&idx) = self.table.get(&id) {
            self.touch(idx);" "        if let Some(&idx) = self.table.get(&id) {"
