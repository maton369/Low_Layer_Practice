#!/usr/bin/env bash
# 02-1 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 02_operating_systems/experiments/02-1/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"; uname -r; gcc --version | sed -n 1p

echo; echo "== ls / | wc -l を自分で組み立てる"
gcc -std=c17 -O1 -Wall -Wextra -o "$out/pipeline" c/pipeline.c && "$out/pipeline"
echo "-- 比較: シェル"; ls / | wc -l

echo; echo "== strace -f: シェルの ls / | wc -l"
strace -f -e trace=pipe,pipe2,clone,clone3,execve,dup2,dup3,wait4,close sh -c 'ls / | wc -l' 2>&1 >/dev/null \
  | grep -vE 'SIGCHLD|resumed|exited|^\+\+\+|ld\.so|/lib|\.so' | head -24

echo; echo "== fork の時間と親のメモリ"
gcc -std=c17 -O2 -Wall -Wextra -o "$out/forkcost" c/forkcost.c && "$out/forkcost"
