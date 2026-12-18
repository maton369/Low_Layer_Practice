#!/usr/bin/env bash
# docs/fs_basics.md の観測（Linux 側。xv6 の解答は含まない）。
# 実行: docker compose run --rm lab bash projects/p21-xv6_fs/examples/run_observe.sh
# ファイルシステムのイメージをファイルとして作り、マウントせずに debugfs（e2fsprogs）で中を見る（特権が要らない）。
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
command -v mkfs.ext4 > /dev/null && command -v debugfs > /dev/null || { echo "e2fsprogs がない"; exit 1; }

# 1 MB ずつ違うバイトの 300 KB と 70 MB のファイル（xv6 の 1 段の間接・2 段の間接の範囲に入る大きさ）
head -c 307200 /dev/urandom > "$out/small.bin"
head -c 73400320 /dev/zero | tr '\0' 'x' > "$out/big.bin"

for kind in ext2 ext4; do
	echo "===== 1. $kind（ブロック 1024 バイト = xv6 と同じ）に 300 KB と 70 MB を書き、ブロックの対応を見る"
	rm -f "$out/$kind.img"
	"mkfs.$kind" -q -b 1024 -F "$out/$kind.img" 100M
	debugfs -w -R "write $out/small.bin small" "$out/$kind.img" > /dev/null 2>&1
	debugfs -w -R "write $out/big.bin big" "$out/$kind.img" > /dev/null 2>&1
	echo "--- small（300 KB）"
	debugfs -R "stat small" "$out/$kind.img" 2>/dev/null | sed -n '/^BLOCKS\|^EXTENTS/,$p' | cut -c1-200 | head -4
	echo "--- big（70 MB）"
	debugfs -R "stat big" "$out/$kind.img" 2>/dev/null | sed -n '/^BLOCKS\|^EXTENTS/,$p' | cut -c1-300 | head -4
done

echo "===== 2. シンボリックリンクの置き場所（ext4）"
debugfs -w -R "symlink short /small" "$out/ext4.img" > /dev/null 2>&1
long=$(printf '/%.0s0123456789' 1 2 3 4 5 6 7)
debugfs -w -R "symlink long $long" "$out/ext4.img" > /dev/null 2>&1
for name in short long; do
	echo "--- $name"
	debugfs -R "stat $name" "$out/ext4.img" 2>/dev/null | grep -E "Type:|Size:|Fast link|EXTENTS|^\(0\)" | head -4
done

echo "===== 3. シンボリックリンクを何段までたどるか（このコンテナの /tmp）"
gcc -std=c17 -Wall -Wextra -Wpedantic -Werror -O1 symloop.c -o "$out/symloop" || exit 1
mkdir -p "$out/links"
"$out/symloop" "$out/links"
echo "--- /tmp のファイルシステム"
stat -f -c "%T" "$out"

echo "===== 4. Linux 7.0 の fs/namei.c（パスをたどる。リンクの段数の上限）を取得"
mkdir -p /work/labs/oss/linux-7.0/fs
[ -f /work/labs/oss/linux-7.0/fs/namei.c ] || curl -fsSL --max-time 90 "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/namei.c?h=v7.0" -o /work/labs/oss/linux-7.0/fs/namei.c
wc -l /work/labs/oss/linux-7.0/fs/namei.c
rm -rf "$out"
