#!/usr/bin/env bash
# docs/container_basics.md の観測。lab-priv の root で動かす。
#   docker compose --profile priv run --rm --user root lab-priv bash projects/p11-container/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
make -s ctr build/probe || exit 1
work=$(mktemp -d)
tests/cgroup_setup.sh up || exit 1
trap 'tests/cgroup_setup.sh down; rm -rf "$work"' EXIT
tests/make_rootfs.sh "$work/rootfs" build/probe

echo "===== 1. コンテナの中から見たマウントの表（/proc/self/mountinfo の 4・5・9 列目: 元の場所、マウント先、種類）"
./ctr run "$work/rootfs" /probe cat /proc/self/mountinfo | awk '{ for (i = 7; $i != "-"; i++); print $4, $5, $(i + 1) }'

echo "===== 2. 中から見た自分の cgroup と namespace"
./ctr run --memory 64 "$work/rootfs" /probe cat /proc/self/cgroup
./ctr run "$work/rootfs" /probe ls /proc/self/ns | tr '\n' ' '; echo

echo "===== 3. ホストから見たコンテナのプロセス"
./ctr run --memory 64 --hostname box "$work/rootfs" /probe sleep 1500 &
sleep 0.5
pid=$(cat /sys/fs/cgroup/ctr-*/cgroup.procs | head -1)
echo "ホストでの PID: $pid"
grep -E '^(NSpid|PPid)' /proc/$pid/status
echo "cgroup: $(cat /proc/$pid/cgroup)"
echo "/proc/$pid/root から見えるもの: $(ls /proc/$pid/root | tr '\n' ' ')"
for ns in pid mnt uts ipc net; do
  printf '%-4s 中 %-22s ホスト %s\n' "$ns" "$(readlink /proc/$pid/ns/$ns)" "$(readlink /proc/self/ns/$ns)"
done
echo "memory.current: $(cat /sys/fs/cgroup/ctr-*/memory.current) バイト"
wait

echo "===== 4. OOM のときの memory.events"
./ctr run --memory 32 "$work/rootfs" /probe alloc 64; echo "終了コード $?"
