#!/usr/bin/env bash
# docs/varargs_basics.md の「観測の実演」を実行する。
# 実行: docker compose run --rm lab bash projects/p02-ft_printf/examples/run_observe.sh
cd /work/projects/p02-ft_printf || exit 1
mkdir -p build
cc -std=c17 -Wall -Wextra -g -O0 -Iinclude -I../p01-libft/include -o build/writes examples/writes.c src/*.c ../p01-libft/src/*.c || exit 1
echo "===== 1. 出力先が端末でないとき（pipe）の write"
strace -e trace=write -o build/writes_pipe.trace ./build/writes | cat > /dev/null
cat build/writes_pipe.trace
echo "===== 2. stdbuf -oL（行ごとに書き出す設定）にしたとき"
strace -e trace=write -o build/writes_line.trace stdbuf -oL ./build/writes | cat > /dev/null
grep -v "^---\|^+++" build/writes_line.trace | grep write
