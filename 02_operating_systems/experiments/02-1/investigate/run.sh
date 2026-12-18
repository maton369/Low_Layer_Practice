#!/usr/bin/env bash
# 02-1 Investigate: ジョブは終わっているのに、ランナーが出力を返さない。
#   docker compose run --rm lab bash 02_operating_systems/experiments/02-1/investigate/run.sh
set -uo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
gcc -std=c17 -O1 -g -Wall -Wextra -o "$out/runner" runner.c

echo "== 1. 症状（5 秒で打ち切る）"
start=$(date +%s%N)
timeout 5 "$out/runner"; echo "  (exit=$?, $(( ($(date +%s%N) - start) / 1000000 )) ms)"

echo; echo "== 2. 止まっている間に、各プロセスが持つ fd を見る"
"$out/runner" > /dev/null 2> "$out/err" &
r=$!
sleep 1
h=$(sed -n 's/.*helper pid=\([0-9]*\).*/\1/p' "$out/err")
for p in $r $h; do
  echo "-- pid $p ($(cat /proc/$p/comm)), state=$(awk '/^State/ {print $2}' /proc/$p/status)"
  for fd in /proc/$p/fd/*; do
    n=${fd##*/}
    # fdinfo の flags は 8 進数。下位 2 ビットが 0 なら O_RDONLY、1 なら O_WRONLY、2 なら O_RDWR
    fl=$(awk '/^flags/ {print $2}' /proc/$p/fdinfo/$n)
    case $(( 8#$fl & 3 )) in 0) m=読み込み;; 1) m=書き込み;; *) m=読み書き;; esac
    echo "   fd $n -> $(readlink $fd)  ($m, flags=$fl)"
  done
done
echo "-- ランナーが止まっているシステムコール（wchan）: $(cat /proc/$r/wchan)"
kill $r $h 2>/dev/null; wait 2>/dev/null

echo; echo "== 3. strace: ヘルパーの fork に pipe の書き込み側が引き継がれているか"
timeout 3 strace -f -e trace=pipe,pipe2,clone,clone3,execve,close,dup2,dup3 "$out/runner" 2>&1 >/dev/null | grep -vE 'SIGCHLD|resumed|exited|SIGTERM|killed|^\+\+\+' | head -20

echo; echo "== 4. 修正版（pipe2 に O_CLOEXEC）"
start=$(date +%s%N)
timeout 5 "$out/runner" fixed; echo "  (exit=$?, $(( ($(date +%s%N) - start) / 1000000 )) ms)"
