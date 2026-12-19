#!/usr/bin/env bash
# examples/summarize.sh のテスト。小さな ftrace の記録を作り、選ぶ行と省く行を確かめる。
#
# 記録の中身（PID は例）:
#   containerd(280) が shim(100) を起動 → shim のスレッド(101) が runc(102) を起動 → runc が runc init(103)
#   同じ時間に、別の shim(900) が別の runc(901) を起動する（混ざったコンテナ。選ばない）
#   runc のスレッドを作る clone（CLONE_THREAD）と、引数の無い seccomp（機能の確かめ）
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/r02test.XXXXXX")
trap 'rm -rf "$work"' EXIT
fail=0

cat > "$work/trace.txt" <<'EOF'
      containerd-280     [001] ..... 1.000000: sched_process_fork: comm=containerd pid=280 child_comm=containerd child_pid=100
 containerd-shim-100     [002] ..... 1.000100: sched_process_exec: filename=/usr/bin/containerd-shim-runc-v2 pid=100 old_pid=100
 containerd-shim-100     [002] ..... 1.000200: sys_clone(clone_flags: 0x50f00, newsp: 0x1, parent_tidptr: 0x2, tls: 0x50f00, child_tidptr: 0)
 containerd-shim-100     [002] ..... 1.000210: sched_process_fork: comm=containerd-shim pid=100 child_comm=containerd-shim child_pid=101
 containerd-shim-101     [003] ..... 1.000300: sys_clone(clone_flags: 0x5111, newsp: 0, parent_tidptr: 0x3, tls: 0, child_tidptr: 0)
 containerd-shim-101     [003] ..... 1.000310: sched_process_fork: comm=containerd-shim pid=101 child_comm=containerd-shim child_pid=102
            runc-102     [004] ..... 1.000400: sched_process_exec: filename=/usr/bin/runc pid=102 old_pid=102
            runc-102     [004] ..... 1.000500: sys_seccomp(op: 0, flags: 1, uargs: 0)
            runc-102     [004] ..... 1.000501: sys_seccomp(op: 1, flags: 2, uargs: 0)
 containerd-shim-900     [005] ..... 1.000550: sys_clone(clone_flags: 0x5111, newsp: 0, parent_tidptr: 0x4, tls: 0, child_tidptr: 0)
 containerd-shim-900     [005] ..... 1.000560: sched_process_fork: comm=containerd-shim pid=900 child_comm=containerd-shim child_pid=901
            runc-901     [006] ..... 1.000570: sched_process_exec: filename=/usr/bin/runc pid=901 old_pid=901
            runc-102     [004] ..... 1.000600: sys_clone(clone_flags: 0x5111, newsp: 0, parent_tidptr: 0x5, tls: 0, child_tidptr: 0)
            runc-102     [004] ..... 1.000610: sched_process_fork: comm=runc pid=102 child_comm=runc child_pid=103
 runc:[0:PARENT]-103     [007] ..... 1.000700: sys_unshare(unshare_flags: 0x6e020080)
            runc-102     [004] ..... 1.000800: sched_process_exit: comm=runc pid=102 prio=120 group_dead=false
         dockerd-321     [008] ..... 1.000900: sys_setns(fd: 0x55, flags: 0x40000000)
            true-103     [007] ..... 1.001000: sys_seccomp(op: 1, flags: 4, uargs: 0x7f00)
EOF

out=$(bash "$here/examples/summarize.sh" "$work/trace.txt")

expect_has() {
  if ! printf '%s\n' "$out" | grep -qF -- "$1"; then echo "FAIL: 出るべき行が無い: $1"; fail=1; fi
}
expect_not() {
  if printf '%s\n' "$out" | grep -qF -- "$1"; then echo "FAIL: 出てはいけない行がある: $1"; fail=1; fi
}

expect_has "sched_process_exec: filename=/usr/bin/containerd-shim-runc-v2 pid=100"   # 根
expect_has "sched_process_exec: filename=/usr/bin/runc pid=102"                      # shim のスレッドの子も子孫
expect_has "sys_unshare(unshare_flags: 0x6e020080)"                                   # 孫
expect_has "sys_setns(fd: 0x55, flags: 0x40000000)"                                   # dockerd の setns
expect_has "sys_seccomp(op: 1, flags: 4, uargs: 0x7f00)"                              # 本物の seccomp フィルター
expect_not "pid=901"                                                                  # 別の shim の子
expect_not "clone_flags: 0x50f00"                                                     # スレッドを作る clone
expect_not "child_pid=101"                                                            # その fork の行
expect_not "group_dead=false"                                                         # スレッドの終わり
expect_not "sys_seccomp(op: 1, flags: 2, uargs: 0)"                                   # 機能の確かめは 1 行にまとめる
[ "$(printf '%s\n' "$out" | grep -c 'sys_seccomp ×n')" -eq 1 ] || { echo "FAIL: 機能の確かめが 1 行にまとまっていない"; fail=1; }

if [ "$fail" -eq 0 ]; then echo "ok summarize_test"; else printf '%s\n' "--- 出力" "$out"; fi
exit "$fail"
