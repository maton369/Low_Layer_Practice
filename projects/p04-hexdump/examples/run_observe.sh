#!/usr/bin/env bash
# docs/hexdump_basics.md の「観測の実演」を実行する。
# 実行: docker compose run --rm lab bash projects/p04-hexdump/examples/run_observe.sh
cd /work/projects/p04-hexdump || exit 1
make -s >/dev/null || exit 1
mkdir -p build
printf 'A' > build/one
printf '0123456789abcdef' > build/sixteen
echo "===== ft_hexdump nope one sixteen（open・read・write だけ）"
strace -e trace=openat,read,write,close -o build/obs.trace ./ft_hexdump build/nope build/one build/sixteen > build/obs.out 2> build/obs.err
echo "終了コード $?"
grep -v 'lib\|/etc/\|\\177ELF' build/obs.trace
echo "----- 標準出力"
cat build/obs.out
echo "----- 標準エラー"
cat build/obs.err
