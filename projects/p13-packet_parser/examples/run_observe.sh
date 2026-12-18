#!/usr/bin/env bash
# docs/packet_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p13-packet_parser/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
cargo build --quiet --release || exit 1
bin=target/release/packet_parser
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "===== 1. tcp4.pcap の先頭のバイト（pcap の頭 24 バイト、1 つ目のパケットの頭 16 バイト、フレーム 74 バイト）"
xxd -g 1 -l $((24 + 16 + 74)) tests/pcaps/tcp4.pcap
echo "--- この行になる"
"$bin" tests/pcaps/tcp4.pcap | head -1

echo "===== 2. 相対の番号（既定）と、そのままの番号（tcpdump -S）"
paste -d '\n' <(tcpdump -nn -r tests/pcaps/tcp4.pcap 2>/dev/null | sed -n 2,4p | sed -E 's/^[0-9:.]+ /既定: /; s/, options.*//') \
              <(tcpdump -nn -S -r tests/pcaps/tcp4.pcap 2>/dev/null | sed -n 2,4p | sed -E 's/^[0-9:.]+ /-S:   /; s/, options.*//')

echo "===== 3. 速さ: 20 万パケット（tcp4.pcap の 10 パケットを 2 万回並べた）"
python3 - "$work/big.pcap" <<'PY'
import sys
data = open("tests/pcaps/tcp4.pcap", "rb").read()
with open(sys.argv[1], "wb") as f:
    f.write(data[:24])
    body = data[24:]
    for _ in range(20000):
        f.write(body)
PY
ls -l "$work/big.pcap" | awk '{printf "大きさ: %.1f MiB\n", $5 / 1048576}'
for i in 1 2 3; do
  s=$(date +%s%N); "$bin" "$work/big.pcap" > "$work/mine"; m=$(( ($(date +%s%N) - s) / 1000000 ))
  s=$(date +%s%N); tcpdump -nn -tt -r "$work/big.pcap" > "$work/theirs" 2>/dev/null; t=$(( ($(date +%s%N) - s) / 1000000 ))
  echo "回 $i: packet_parser ${m} ms、tcpdump ${t} ms"
done
cmp -s "$work/mine" "$work/theirs" && echo "出力は同じ（$(wc -l < "$work/mine") 行）" || echo "出力が違う"
echo "--- システムコール（strace -c の上位）"
strace -c -o "$work/s1" "$bin" "$work/big.pcap" > /dev/null; strace -c -o "$work/s2" tcpdump -nn -tt -r "$work/big.pcap" > /dev/null 2>&1
echo "packet_parser:"; sed -n '3,6p' "$work/s1"
echo "tcpdump:";       sed -n '3,6p' "$work/s2"
