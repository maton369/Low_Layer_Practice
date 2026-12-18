#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p32-mvcc の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
here=$(pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mutant() {
  local name=$1 file=$2 from=$3 to=$4
  rm -rf "$work/p"; mkdir -p "$work/p"; cp -r Cargo.toml src tests examples "$work/p/"
  # 写しの場所から、p30 の crc32 を指し直す
  sed -i "s|path = \"../p30-kv_log\"|path = \"$here/../p30-kv_log\"|" "$work/p/Cargo.toml"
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
mutant "スナップショットを見ず、一番新しい版を読む" db.rs \
  "self.versions.get(key)?.iter().rev().find(|v| v.ts <= ts)" "self.versions.get(key)?.iter().rev().find(|v| v.ts <= ts || true)"
mutant "Snapshot で、書き込みの衝突を確かめない" db.rs \
  "if self.level != Level::LastWriterWins {" "if false {"
mutant "Serializable で、読んだキーを確かめない" db.rs \
  "if self.level == Level::Serializable {" "if false {"
mutant "commit で WAL を fsync しない" db.rs \
  "wal.append(&commit, self.db.opts.sync)?;" "wal.append(&commit, self.db.opts.sync && false)?;"
mutant "WAL の切れた末尾を切り捨てない" wal.rs \
  "            file.set_len(off as u64)?;" ""
mutant "gc で、動いているトランザクションを見ない" db.rs \
  "let oldest = st.active.keys().next().copied().unwrap_or(st.last_ts);" "let oldest = st.last_ts;"
mutant "abort したトランザクションを、動いている表から外さない" db.rs \
  "    pub fn abort(mut self) {
        self.finished = true;
        self.db.leave(self.start_ts);" "    pub fn abort(mut self) {
        self.finished = true;"
