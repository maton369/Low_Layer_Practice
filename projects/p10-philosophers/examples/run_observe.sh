#!/usr/bin/env bash
# docs/philo_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p10-philosophers/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
make -s philo || exit 1
out=$(mktemp -d)
cc -std=c17 -O1 examples/jitter.c -o "$out/jitter" || exit 1

echo "===== 1. 眠りの遅れ（3 回）"
for i in 1 2 3; do "$out/jitter"; done

echo "===== 2. 「死ぬまで 410 ms」の 4 人で、食べ始めの間隔が最も長かった人（10 回）"
for i in $(seq 1 10); do
  ./philo 4 410 200 200 10 | awk '$3 == "is" && $4 == "eating" { if ($2 in last) { gap = $1 - last[$2]; if (gap > worst) worst = gap } last[$2] = $1 }
    / died/ { died = $0 } END { printf "最長 %d ms%s\n", worst, died ? "（" died "）" : "" }'
done

echo "===== 3. デッドロック: 全員が左のフォークを先に取る版を、2 人・速い設定で動かし、gdb で止まった場所を見る"
rm -rf "$out/m" && cp -r src "$out/m"
python3 - "$out/m/table.c" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
s = s.replace("    p->first = &t->forks[left < right ? left : right];\n    p->second = &t->forks[left < right ? right : left];",
              "    p->first = &t->forks[left];\n    p->second = &t->forks[right];")
open(p, "w").write(s)
PY
cc -std=c17 -g -O0 -pthread -I"$out/m" -o "$out/deadlock" "$out"/m/*.c
"$out/deadlock" 2 800 1 1 100000 > "$out/log" &
pid=$!
sleep 3
echo "3 秒後の状態: $(kill -0 $pid 2>/dev/null && echo 動いている（止まっている？）|| echo 終わった)"
for task in /proc/$pid/task/*; do echo "スレッド $(basename "$task"): $(cat "$task/wchan" 2>/dev/null)（$(awk '{print $3}' "$task/stat")）"; done
gdb -q -batch -p $pid -ex "thread apply all bt 6" 2>/dev/null | grep -E "^Thread|^#[0-9]" | sed -E 's/0x[0-9a-f]+ in //' | cut -c1-110
kill -9 $pid 2>/dev/null
rm -rf "$out"
