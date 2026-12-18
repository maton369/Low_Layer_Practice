#!/usr/bin/env bash
# docs/malloc_basics.md の計測。
# 実行: docker compose run --rm lab bash projects/p06-malloc/examples/run_measure.sh
cd /work/projects/p06-malloc || exit 1
make -s >/dev/null || exit 1
mkdir -p build
LIB=$(realpath libft_malloc.so)
cc -std=c17 -O2 -Iinclude -o build/show_demo examples/show_demo.c
cc -std=gnu17 -O2 -pthread -o build/bench examples/bench.c
echo "===== show_alloc_mem（malloc(42)・malloc(4242)・malloc(424242)）"
LD_PRELOAD=$LIB ./build/show_demo
echo "===== 速さと断片化（glibc の malloc）"
./build/bench 1; ./build/bench 8 | head -1
echo "===== 速さと断片化（libft_malloc.so）"
LD_PRELOAD=$LIB ./build/bench 1; LD_PRELOAD=$LIB ./build/bench 8 | head -1
echo "===== ls -la /usr/bin が呼んだ malloc の仲間（ltrace -c。ls 自身からの呼び出しだけ）"
ltrace -c -e malloc+free+realloc+calloc ls -la /usr/bin 2>&1 >/dev/null | tail -7
