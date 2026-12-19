#!/usr/bin/env bash
# trace_events.sh: VM 全体の ftrace のイベントを記録する（lab-priv の root の中で動かす）。
# run_observe.sh（ホスト側）から起動される。記録を始めたら $1.ready を作り、$1.done ができるか 60 秒で止めて、
# 記録を $1 に書く。
#
# 読む順番
#   前: docs/container_chain.md の 2 節（dockerd → containerd → shim → runc → runc init の段）
#   使われる: examples/run_observe.sh
#
# 記録するイベント（7.0.14-linuxkit で、どれも events/ にあることを確かめた）:
#   sched_process_fork / exec / exit   プロセスの親子と exec（どのプログラムになったか）
#   task_rename                        prctl(PR_SET_NAME) などで名前が変わった（runc の nsexec の段の名前が見える）
#   sys_enter_clone・clone3・unshare・setns・pivot_root・sethostname・seccomp
#                                      namespace・rootfs・seccomp に関係するシステムコール
#   cgroup_mkdir・cgroup_attach_task   cgroup を作った・プロセスを入れた
set -u
out=$1
T=/sys/kernel/tracing
[ -e $T/trace ] || mount -t tracefs nodev $T || exit 1
events="sched/sched_process_fork sched/sched_process_exec sched/sched_process_exit task/task_rename
  syscalls/sys_enter_clone syscalls/sys_enter_clone3 syscalls/sys_enter_unshare syscalls/sys_enter_setns
  syscalls/sys_enter_pivot_root syscalls/sys_enter_sethostname syscalls/sys_enter_seccomp
  cgroup/cgroup_mkdir cgroup/cgroup_attach_task"
cleanup() {
  echo 0 > $T/tracing_on
  for e in $events; do echo 0 > $T/events/$e/enable; done
}
trap cleanup EXIT

echo nop > $T/current_tracer
echo 16384 > $T/buffer_size_kb   # 1 CPU あたり 16 MiB。docker run の数秒分のイベントが溢れないように
echo > $T/trace
for e in $events; do echo 1 > $T/events/$e/enable; done
echo 1 > $T/tracing_on
touch "$out.ready"

for _ in $(seq 600); do
  [ -e "$out.done" ] && break
  sleep 0.1
done
sleep 0.5
echo 0 > $T/tracing_on
grep -v '^#' $T/trace > "$out"
rm -f "$out.ready" "$out.done"
echo "trace_events: $(wc -l < "$out") lines → $out"
