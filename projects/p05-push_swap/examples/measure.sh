#!/usr/bin/env bash
# docs/push_swap_basics.md の計測。最適化（-O2）だけでビルドした push_swap と checker で測る。
# 実行: docker compose run --rm lab bash projects/p05-push_swap/examples/measure.sh
cd /work/projects/p05-push_swap || exit 1
mkdir -p build
cc -std=c17 -O2 -I../p01-libft/include -I../p02-ft_printf/include -o build/ps_fast src/*.c ../p01-libft/src/*.c ../p02-ft_printf/src/*.c || exit 1
cc -std=c17 -O2 -o build/checker_fast tests/checker.c || exit 1

echo "===== コメントの例: push_swap 5 2 0 4 1 3"
./build/ps_fast 5 2 0 4 1 3 | tr '\n' ' '; echo
./build/ps_fast 5 2 0 4 1 3 | ./build/checker_fast 5 2 0 4 1 3

echo "===== 4・5 個のすべての並び順（最大と、KO の数）"
python3 - <<'PY'
import itertools, subprocess
for n in (3, 4, 5):
    worst, ko = 0, 0
    for p in itertools.permutations(range(n)):
        args = [str(x) for x in p]
        out = subprocess.run(["./build/ps_fast", *args], capture_output=True, text=True).stdout
        r = subprocess.run(["./build/checker_fast", *args], input=out, capture_output=True, text=True)
        if r.stdout.strip() != "OK": ko += 1
        worst = max(worst, len(out.split()))
    print(f"n={n}: {len(list(itertools.permutations(range(n))))} 通り、最大 {worst} 回、KO {ko}")
PY

echo "===== ランダムな入力（100 回ずつ。平均と最大）"
python3 - <<'PY'
import random, subprocess, time
random.seed(1)
for n in (100, 500):
    counts = []
    t0 = time.time()
    for _ in range(100):
        args = [str(x) for x in random.sample(range(-50000, 50000), n)]
        out = subprocess.run(["./build/ps_fast", *args], capture_output=True, text=True).stdout
        counts.append(len(out.split()))
    print(f"n={n}: 平均 {sum(counts)//len(counts)}、最小 {min(counts)}、最大 {max(counts)}（100 回、{time.time()-t0:.1f} 秒）")
PY
