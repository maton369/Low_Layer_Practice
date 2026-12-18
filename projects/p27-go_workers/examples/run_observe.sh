#!/usr/bin/env bash
# docs/workers_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p27-go_workers/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
echo "===== 1. goroutine の漏れを作って見つける"
go run ./examples/leak
echo "===== 2. Go のランタイムの版と、チャネルの送信で眠るところ（runtime/chan.go）"
go version
grep -n "gopark(chanparkcommit" "$(go env GOROOT)/src/runtime/chan.go"
echo "===== 3. golang.org/x/sync の errgroup を取得"
mkdir -p /work/labs/oss/x-sync-0.8.0
[ -f /work/labs/oss/x-sync-0.8.0/errgroup.go ] || curl -fsSL --max-time 60 https://raw.githubusercontent.com/golang/sync/v0.8.0/errgroup/errgroup.go -o /work/labs/oss/x-sync-0.8.0/errgroup.go
wc -l /work/labs/oss/x-sync-0.8.0/errgroup.go
