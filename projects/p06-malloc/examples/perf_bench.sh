#!/usr/bin/env bash
# 自作の malloc のどこで時間を使っているかを perf で見る（lab-priv で実行する。perf_event_open が要るため）。
# 実行: docker compose --profile priv run --rm lab-priv bash projects/p06-malloc/examples/perf_bench.sh
cd /work/projects/p06-malloc || exit 1
make -s >/dev/null && mkdir -p build
cc -std=gnu17 -O2 -pthread -o build/bench examples/bench.c
LIB=$(realpath libft_malloc.so)
echo "CPU の数: $(nproc)"
echo "===== 1 スレッド: 時間を使っている関数"
LD_PRELOAD=$LIB perf record -q -g -o build/perf.data ./build/bench 1 > /dev/null 2>&1
perf report -i build/perf.data --no-children --stdio --percent-limit 3 2>/dev/null | grep -E "^ +[0-9]+\.[0-9]+%" | head -8
echo "===== 2 スレッド: 文脈の切り替えと時間（perf stat）"
LD_PRELOAD=$LIB perf stat -e task-clock,context-switches,cpu-migrations ./build/bench 2 2>&1 | grep -E "スレッド|task-clock|context-switches|seconds time elapsed"
echo "===== 2 スレッド: 時間を使っている関数"
LD_PRELOAD=$LIB perf record -q -g -o build/perf2.data ./build/bench 2 > /dev/null 2>&1
perf report -i build/perf2.data --no-children --stdio --percent-limit 3 2>/dev/null | grep -E "^ +[0-9]+\.[0-9]+%" | head -8
