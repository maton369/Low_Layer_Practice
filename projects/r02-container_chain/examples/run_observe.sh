#!/usr/bin/env bash
# run_observe.sh: docker run 1 回の間に、Docker Desktop の Linux VM の中で起きるプロセスの生成と
# namespace のシステムコールを記録する（ホストの Mac で、リポジトリの根から動かす）。
#
#   bash projects/r02-container_chain/examples/run_observe.sh
#
# 読む順番
#   前: docs/container_chain.md
#   使う: examples/trace_events.sh（lab-priv の中で記録する）、examples/summarize.sh（記録を要約する）
#
# 【環境】Docker Desktop（Engine 29.9.2、containerd v2.4.2、runc 1.5.2、VM のカーネル 7.0.14-linuxkit arm64）。
# 記録する側（lab-priv）と、観測される側（true を動かしてすぐ終わる）の 2 つのコンテナが、一時的に同時に動く。
# 観測される側は --memory 1g --cpus 2 で制限する（AGENTS.md §7）。イメージは手元のものを使い、取得しない。
set -eu
root=$(cd "$(dirname "$0")/../../.." && pwd)
out_host="$root/labs/r02/trace.txt"
out_ctr=/work/labs/r02/trace.txt
image=low-layer-practice:latest
mkdir -p "$root/labs/r02"
rm -f "$out_host" "$out_host.ready" "$out_host.done"

docker image inspect "$image" > /dev/null   # 無ければここで止まる（取得しない）

docker compose --project-directory "$root" --profile priv run --rm -T --user root lab-priv \
  bash /work/projects/r02-container_chain/examples/trace_events.sh "$out_ctr" &
tracer=$!
for _ in $(seq 300); do [ -e "$out_host.ready" ] && break; sleep 0.1; done
[ -e "$out_host.ready" ] || { echo "記録が始まらない"; kill $tracer; exit 1; }

# 観測される docker run。名前とホスト名を決めておき、記録の中で見分ける
start=$(date +%s.%N 2>/dev/null || date +%s)
docker run --rm --memory 1g --cpus 2 --name r02-observed --hostname r02-observed "$image" true
echo "docker run: exit=$?"
touch "$out_host.done"
wait $tracer

docker compose --project-directory "$root" run --rm -T lab bash /work/projects/r02-container_chain/examples/summarize.sh "$out_ctr"
