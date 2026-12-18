#!/usr/bin/env bash
# docs/cow_basics.md の観測（Linux 側。xv6 の解答は含まない）。
# 実行: docker compose run --rm lab bash projects/p20-xv6_cow/examples/run_observe.sh
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -O1 cow.c -o "$out/cow" || exit 1
echo "===== 1. fork の後、子と親が書いたときのフォルト"
"$out/cow"
echo "===== 2. Linux 7.0 の mm/memory.c（書き込みのフォルトで、写すか・そのまま使うかを決める do_wp_page）を取得"
mkdir -p /work/labs/oss/linux-7.0/mm
[ -f /work/labs/oss/linux-7.0/mm/memory.c ] || curl -fsSL --max-time 90 "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/mm/memory.c?h=v7.0" -o /work/labs/oss/linux-7.0/mm/memory.c
wc -l /work/labs/oss/linux-7.0/mm/memory.c
rm -rf "$out"
