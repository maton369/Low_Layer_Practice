#!/usr/bin/env bash
# p13-packet_parser のテスト: clippy、cargo test（tests/robustness.rs）、tcpdump の出力との比べ合わせ。
# 使い方: tests/run_tests.sh（p13-packet_parser の中で。make test から）
set -u
cd "$(dirname "$0")/.." || exit 1
status=0
echo "--- cargo clippy -- -D warnings"
cargo clippy --quiet --all-targets -- -D warnings || status=1
echo "--- cargo test"
cargo test --quiet --release 2>&1 | grep -E "^test result|panicked|FAILED|failed" || true
cargo test --quiet --release > /dev/null 2>&1 || { echo "  FAIL cargo test"; status=1; }
cargo build --quiet --release || exit 1
# CARGO_TARGET_DIR を変えて動かすこともある（make validate・tests/mutants.sh）。その場所のバイナリを使う
bin=${CARGO_TARGET_DIR:-target}/release/packet_parser
[ -x "$bin" ] || { echo "  FAIL バイナリがない: $bin"; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "--- tcpdump $(tcpdump --version 2>&1 | head -1 | awk '{print $3}') -nn -tt -r との比べ合わせ"
for f in tests/pcaps/*.pcap; do
  name=$(basename "$f")
  "$bin" "$f" > "$work/mine" 2>/dev/null
  tcpdump -nn -tt -r "$f" > "$work/theirs" 2>/dev/null
  if diff -q "$work/mine" "$work/theirs" > /dev/null; then
    echo "  OK   $name（$(wc -l < "$work/theirs") 行が同じ）"
  else
    echo "  FAIL $name"; diff "$work/mine" "$work/theirs" | head -10; status=1
  fi
done

echo "--- 壊れたファイル"
head -c 500 tests/pcaps/tcp4.pcap > "$work/cut.pcap"
"$bin" "$work/cut.pcap" > "$work/out" 2> "$work/err"; st=$?
if [ "$st" -eq 1 ] && [ "$(wc -l < "$work/out")" -gt 0 ] && grep -q "truncated dump file" "$work/err"; then
  echo "  OK   途中で終わるファイル: 読めた $(wc -l < "$work/out") 行を書き、理由を書いて 1"
else
  echo "  FAIL 途中で終わるファイル（$st）"; status=1
fi
"$bin" Cargo.toml > /dev/null 2> "$work/err"; st=$?
if [ "$st" -eq 1 ] && grep -q "bad magic" "$work/err"; then
  echo "  OK   pcap でないファイル: 1 で終わる"
else
  echo "  FAIL pcap でないファイル（$st）"; status=1
fi
[ "$status" -eq 0 ] && echo "p13-packet_parser: all passed" || echo "p13-packet_parser: FAILED"
exit $status
