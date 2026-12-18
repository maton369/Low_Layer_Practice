#!/usr/bin/env bash
# docs/mmap_basics.md の観測（Linux 側。xv6 の解答は含まない）。
# 実行: docker compose run --rm lab bash projects/p22-xv6_mmap/examples/run_observe.sh
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -O1 mmapfile.c -o "$out/mmapfile" || exit 1
echo "===== 1〜3. ファイルの mmap"
"$out/mmapfile" "$out/data.bin"
echo "===== 4. フォルトのとき、周りのページもまとめて対応させる量（fault-around）"
cat /sys/kernel/debug/fault_around_bytes 2>/dev/null || echo "（/sys/kernel/debug は、このコンテナからは読めない）"
echo "===== 5. 実行ファイルも mmap で写されている（このシェルの /proc/self/maps の先頭）"
head -5 /proc/self/maps
rm -rf "$out"
