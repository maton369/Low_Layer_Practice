#!/usr/bin/env bash
# 01-1 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-1/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"; gcc --version | head -1; go version; rustc --version

echo; echo "== Go の append の容量"
(cd go/growth && go run .)

echo; echo "== Go: 容量を先に確保するか（1 万要素）"
(cd go/growth && go test -run '^$' -bench . -benchmem -count 5 | grep -E '^Benchmark' | sort)

echo; echo "== Rust の Vec の容量"
rustc -O -o "$out/growth" rust/growth.rs && "$out/growth"

echo; echo "== C: 伸ばし方とコピー量"
gcc -std=c17 -O2 -o "$out/strategy" c/strategy.c && "$out/strategy"

echo; echo "== C: realloc 版のシステムコール（mremap が使われるか）"
strace -f -c -e trace=mmap,mremap,munmap,brk "$out/strategy" 2>&1 >/dev/null | grep -E 'calls|mmap|mremap|munmap|brk|total'

echo; echo "== C: 容量が増えた後の古いポインタ（ASan）"
gcc -std=c17 -g -O1 -fsanitize=address -fno-omit-frame-pointer -o "$out/inv" c/invalidate.c ../../exercises/01-1-vec/vec.c
"$out/inv" 2>&1 | grep -E 'ERROR|READ|#[0-3] |freed by|previously allocated' | head -8 || true
