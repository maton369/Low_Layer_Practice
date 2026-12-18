#!/usr/bin/env bash
# p11-container のテスト。lab-priv コンテナの中で、root で動かす（namespace・mount・cgroup に権限が要る）。
#   docker compose --profile priv run --rm --user root lab-priv bash -c 'cd projects/p11-container && make test'
# 使い方: tests/run_tests.sh <ctr> <probe>
set -u
[ "$(id -u)" -eq 0 ] || { echo "root で動かす（--user root）"; exit 1; }
ctr=$(realpath "$1") probe=$(realpath "$2")
here=$(dirname "$(realpath "$0")")
work=$(mktemp -d)
rootfs=$work/rootfs
pass=0 fail=0
"$here/cgroup_setup.sh" up || { echo "cgroup の準備に失敗"; exit 1; }
trap '"$here/cgroup_setup.sh" down; rm -rf "$work"' EXIT
"$here/make_rootfs.sh" "$rootfs" "$probe"

ok() { pass=$((pass + 1)); echo "  OK   $1"; }
ng() { fail=$((fail + 1)); echo "  FAIL $1"; [ -f "$work/err" ] && sed 's/^/    | /' "$work/err" | head -6; }
# c <ctr run の引数…>: 標準出力を out、標準エラーを err、終了コードを st に
c() { timeout -k 2 20 "$ctr" run "$@" > "$work/out" 2> "$work/err" < /dev/null; st=$?; }
out() { cat "$work/out"; }
mounts_before=$(wc -l < /proc/self/mountinfo)

# 1. PID namespace: コンテナの中の最初のプロセスは PID 1
c "$rootfs" /bin/sh -c 'echo $$'
[ "$st" -eq 0 ] && [ "$(out)" = 1 ] && ok "中の sh は PID 1" || ng "中の sh は PID 1（$(out)、st=$st）"

# 2. UTS namespace: ホスト名は中だけで変わる
host_name=$(hostname)
# rootfs に cat はないので、dash の組み込みの read で読む
c --hostname box "$rootfs" /bin/sh -c 'read name < /proc/sys/kernel/hostname; echo $name'
[ "$(out)" = box ] && [ "$(hostname)" = "$host_name" ] && ok "ホスト名は中だけ box（外は $host_name のまま）" || ng "ホスト名（中 $(out)、外 $(hostname)）"

# 3. pivot_root: / は rootfs。古い /（.oldroot）は残っていない
c "$rootfs" /probe ls /
want=$(cd "$rootfs" && ls -A | sort | tr '\n' ' ')
[ "$(out | tr '\n' ' ')" = "$want" ] && ok "/ の中身は rootfs と同じ（$want）" || ng "/ の中身（$(out | tr '\n' ' ')、want $want）"

# 4. ホストのファイルは見えない（このテストのファイルがある /work も、ホストの /tmp の作業場所も、
#    pivot_root で古い / を置いた /.oldroot も。/.oldroot が残っていると、その下からホストの全部をたどれる）
c "$rootfs" /bin/sh -c "[ -e /work ] || [ -e $work ] || [ -e /.oldroot ] && echo visible || echo hidden"
[ "$(out)" = hidden ] && ok "ホストのファイルは見えない" || ng "ホストのファイルは見えない（$(out)）"

# 5. /proc はこの PID namespace のもの: 見えるプロセスは自分 1 つだけ
c "$rootfs" /probe procs
[ "$(out)" = 1 ] && ok "/proc に見えるプロセスは 1 つ" || ng "/proc に見えるプロセス（$(out)）"

# 6. 終了コードを外に伝える
c "$rootfs" /bin/sh -c 'exit 7'
[ "$st" -eq 7 ] && ok "終了コード 7 が外に伝わる" || ng "終了コード（$st）"

# 7. memory.max: 32 MiB の上限で 64 MiB に触ると OOM で殺される（SIGKILL → 137）。8 MiB なら動く
c --memory 32 "$rootfs" /probe alloc 64
oom_st=$st; grep -q "OOM killer" "$work/err" && oom_msg=1 || oom_msg=0
c --memory 32 "$rootfs" /probe alloc 8
if [ "$oom_st" -eq 137 ] && [ "$oom_msg" -eq 1 ] && [ "$st" -eq 0 ] && [ "$(out)" = allocated ]; then ok "--memory 32: 64 MiB は OOM（137）、8 MiB は動く"
else ng "--memory 32（64 MiB: st=$oom_st msg=$oom_msg、8 MiB: st=$st）"; fi

# 8. cpu.max: 0.5 CPU の上限で 1500 ms 回すと、使えた CPU の時間はおよそ半分
c --cpus 0.5 "$rootfs" /probe spin 1500
limited=$(out)
c "$rootfs" /probe spin 1500
free=$(out)
if [ "$limited" -ge 500 ] && [ "$limited" -le 1000 ] && [ "$free" -ge 1300 ]; then ok "--cpus 0.5: CPU の時間 ${limited} ms（上限なし ${free} ms）"
else ng "--cpus 0.5（${limited} ms、上限なし ${free} ms）"; fi

# 9. pids.max: タスク（スレッドを含む）は 6 つまで。fork が断られると dash は "Cannot fork" で終わる。
#    PID 1（sh）が終わると、同じ PID namespace の残り（眠っている probe）はカーネルに殺されるので、すぐに終わる。
#    probe（Go）は 1 つで複数のスレッドを使うので、断られるまでに起動できる数は実行ごとに変わる【観測（1〜3 回）】
start=$(date +%s%N)
c --pids 6 "$rootfs" /bin/sh -c 'i=0; while [ $i -lt 10 ]; do /probe sleep 3000 & i=$((i+1)); done; echo done'
ms=$(( ($(date +%s%N) - start) / 1000000 ))
if grep -q "fork refused" "$work/err" && grep -q "Cannot fork" "$work/err" && [ "$ms" -lt 2500 ]; then ok "--pids 6: fork が断られ、PID 1 が終わると残りも終わる（${ms} ms、$(grep -o 'refused [0-9]* time' "$work/err")）"
else ng "--pids 6（${ms} ms、$(out)）"; fi

# 10. ホストから見たコンテナのプロセス: 別の PID を持ち、NSpid に 2 つの番号（ホストでの番号と、中での 1）がある
"$ctr" run "$rootfs" /probe sleep 1500 > /dev/null 2>&1 &
bg=$!
sleep 0.5
inner=$(cat /sys/fs/cgroup/ctr-*/cgroup.procs 2>/dev/null | head -1)
nspid=$(awk '/^NSpid/ {print $2, $3}' "/proc/$inner/status" 2>/dev/null)
uts_in=$(readlink "/proc/$inner/ns/uts" 2>/dev/null); uts_out=$(readlink /proc/self/ns/uts)
wait $bg
if [ -n "$inner" ] && [ "$nspid" = "$inner 1" ] && [ "$uts_in" != "$uts_out" ]; then ok "ホストからは PID $inner、中では 1（NSpid: $nspid）。UTS namespace が別"
else ng "ホストから見たプロセス（PID [$inner]、NSpid [$nspid]、uts $uts_in と $uts_out）"; fi

# 11. マウントがホストに漏れていない、cgroup が残っていない
mounts_after=$(wc -l < /proc/self/mountinfo)
left=$(find /sys/fs/cgroup -maxdepth 1 -name 'ctr-*' | wc -l)
[ "$mounts_before" -eq "$mounts_after" ] && [ "$left" -eq 0 ] && ok "マウントの数は変わらず（$mounts_after）、cgroup も残らない" || ng "後片付け（マウント $mounts_before → $mounts_after、cgroup $left 個）"

# 12. 引数の誤り
"$ctr" run > /dev/null 2>&1; [ $? -eq 2 ] && ok "引数なしは 2" || ng "引数なしは 2"

echo "p11-container: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
