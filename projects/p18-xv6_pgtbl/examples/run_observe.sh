#!/usr/bin/env bash
# docs/pgtbl_basics.md の観測（Linux 側。xv6 の解答は含まない）。
# 実行: docker compose run --rm lab bash projects/p18-xv6_pgtbl/examples/run_observe.sh
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
echo "===== 0. 透過的ヒュージページ（THP）の設定"
cat /sys/kernel/mm/transparent_hugepage/enabled
echo "===== 1〜3. pagemap・ページフォルト・THP"
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -O0 pagemap.c -o "$out/pagemap" || exit 1
"$out/pagemap" > "$out/log.txt"
grep -v -E "^[0-9a-f]+-[0-9a-f]+ |^[A-Z][A-Za-z_]+:" "$out/log.txt"
addr=$(sed -n 's/^   この 4 MB の番地: 0x//p' "$out/log.txt")
echo "----- smaps のうち、4 MB を含む領域の AnonHugePages"
python3 - "$addr" "$out/log.txt" <<'PY'
import re, sys
target = int(sys.argv[1], 16)
hit = False
for line in open(sys.argv[2]):
    m = re.match(r"([0-9a-f]+)-([0-9a-f]+) ", line)
    if m:
        hit = int(m.group(1), 16) <= target < int(m.group(2), 16)
        if hit:
            print(line.split()[0])
    elif hit and re.match(r"(Size|Rss|AnonHugePages):", line):
        print("  " + " ".join(line.split()))
PY
echo "===== 4. Linux の pagemap の読み出し（fs/proc/task_mmu.c）を取得"
mkdir -p /work/labs/oss/linux-7.0/fs/proc
curl -fsSL --max-time 90 "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/proc/task_mmu.c?h=v7.0" -o /work/labs/oss/linux-7.0/fs/proc/task_mmu.c && wc -l /work/labs/oss/linux-7.0/fs/proc/task_mmu.c
rm -rf "$out"
