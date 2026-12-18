#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p13-packet_parser の中で）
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
  [ $? -eq 0 ] || { echo "  ??   $name: 置き換える文字列が見つからない（解答の書き方が変わった）"; return; }
  # 終わらない誤り（ループ）もあるので、時間で切る
  if (cd "$work/p" && CARGO_TARGET_DIR="$work/target" timeout -k 5 120 tests/run_tests.sh > "$work/log" 2>&1); then
    echo "  NG   $name: テストが通ってしまった"
  else
    local why
    why=$(grep -m1 -E '^  FAIL |panicked at|overflow|timed out' "$work/log" | sed 's/^ *//' | cut -c1-90)
    [ -z "$why" ] && why="時間切れ（終わらない）"
    echo "  OK   $name: $why"
  fi
}
mutant "相対の番号で向き（rev）を見ない" tcp.rs \
  "let rev = sport > dport || (sport == dport && src > dst);" "let rev = false;"
mutant "IPv4 のヘッダの長さを 20 に決めつける" ip.rs \
  "buf.from(hlen as usize)," "buf.from(20),"
mutant "切り詰めの印で、オプションの位置を見ない" tcp.rs \
  'ctx.push(if first { " [|tcp]" } else { " [|tcp]>" });' 'ctx.push(" [|tcp]>");'
mutant "UDP の長さが 8 未満かを確かめない（引き算の桁あふれ）" ip.rs \
  "    if length < 8 {
        ports(ctx, sport, dport);" "    if false {
        ports(ctx, sport, dport);"
mutant "TCP のヘッダが長さより長いかを確かめない（引き算の桁あふれ）" tcp.rs \
  "    if hlen > length {
        let _ = write!(ctx.out, \" [bad hdr length {hlen} - too long, > {length}]\");" "    if false {
        let _ = write!(ctx.out, \" [bad hdr length {hlen} - too long, > {length}]\");"
mutant "DNS の圧縮のポインターが、自分を指すのを許す（終わらない）" dns.rs \
  "if offset >= max_offset {" "if offset > max_offset {"
mutant "pcap の caplen の上限を確かめない" pcap.rs \
  "if caplen > MAX_CAPLEN || caplen > len" "if caplen > len"
