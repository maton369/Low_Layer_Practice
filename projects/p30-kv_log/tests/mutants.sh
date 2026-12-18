#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p30-kv_log の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mutant() {
  local name=$1 file=$2 from=$3 to=$4
  rm -rf "$work/p"; mkdir -p "$work/p"; cp -r Cargo.toml src tests "$work/p/"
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
    echo "  OK   $name: $(grep -m1 -E '^  FAIL |panicked at|assertion' "$work/log" | sed 's/^ *//' | cut -c1-100)"
  fi
}
mutant "CRC を確かめない" record.rs \
  "    if crc32::crc32(body) != crc {" "    if crc32::crc32(body) != crc && false {"
mutant "切れた末尾を切り捨てない（ごみの後ろに書き足す）" store.rs \
  "                    file.set_len(off as u64)?;" ""
mutant "削除の印を書かず、keydir から外すだけ" store.rs \
  "        let bytes = record::encode(key, None).ok_or(Error::TooLarge)?;
        self.append(&bytes)?;" "        let bytes = record::encode(key, None).ok_or(Error::TooLarge)?;"
mutant "圧縮で、古いセグメントを大きい順に消す" store.rs \
  "            .filter(|&id| id < new_id)
            .collect();" "            .filter(|&id| id < new_id)
            .rev()
            .collect();"
mutant "古いセグメントの壊れも、黙って切り捨てる" store.rs \
  "                    if !is_last {" "                    if false {"
mutant "セグメントを切り替えても、番地を 0 に戻さない" store.rs \
  "        self.active = id;
        self.active_len = 0;" "        self.active = id;"
mutant "開いたときに一時ファイルを消さない" store.rs \
  "                fs::remove_file(dir.join(&name))?;" ""
