#!/usr/bin/env bash
# r03 の観測。lab のコンテナの中で動かす（特権は要らない）。
#   docker compose run --rm lab bash /work/projects/r03-go_runtime/examples/run_observe.sh
#
# 読む順番
#   前: docs/go_runtime.md
#   使う: examples/observe/main.go
#
# 【環境】Go 1.27.5、linux/arm64、Docker Desktop の VM（CPU 10）。
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=$(mktemp -d)/observe
trap 'rm -rf "$(dirname "$bin")"' EXIT
(cd "$here/observe" && go vet . && go build -o "$bin" .)
echo "go: $(go version)"

echo
echo "== 1. スレッドの数: netpoller の待ちと、システムコールの待ち（GOMAXPROCS=2） =="
GOMAXPROCS=2 "$bin" threads

echo
echo "== 2. 割り込み: P が 1 つで、回り続ける goroutine の横の main =="
for i in 1 2 3; do "$bin" preempt; done
for i in 1 2 3; do GODEBUG=asyncpreemptoff=1 "$bin" preempt; done

echo
echo "== 3. スケジューラの記録（GODEBUG=schedtrace=100、threads の始めの部分） =="
GOMAXPROCS=2 GODEBUG=schedtrace=100 "$bin" threads 2>&1 | grep -E "^SCHED" | head -6

echo
echo "== 4. GC（GODEBUG=gctrace=1）: GOGC=100 と GOGC=50 =="
for g in 100 50; do
  echo "-- GOGC=$g"
  GOGC=$g GODEBUG=gctrace=1 "$bin" gc 2>&1 | grep -E "^gc [0-9]+ |^gc:" | tail -4
done
