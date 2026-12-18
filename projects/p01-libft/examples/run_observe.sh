#!/usr/bin/env bash
# docs/memory_basics.md の「観測の実演」を全部実行する。
# 実行: docker compose run --rm lab bash projects/p01-libft/examples/run_observe.sh
cd /work/projects/p01-libft || exit 1
make -s observe || exit 1
echo "===== 1. gdb で ft_memmove の箱の書き換えを 1 回ずつ見る"
gdb -q -batch -x examples/memmove.gdb build/observe_memmove 2>&1
echo "===== 2. 範囲外の書き込みを ASan で見る"
ASAN_OPTIONS=color=never ./build/overflow 2>&1 | head -30
echo "===== 3. 実際に動く strlen"
gdb -q -batch -x examples/which_strlen.gdb build/which_strlen 2>&1
