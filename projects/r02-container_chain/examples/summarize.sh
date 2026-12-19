#!/usr/bin/env bash
# summarize.sh: trace_events.sh の記録から、観測した docker run の分だけを選んで、段の順に並べる。
# 使い方（lab のコンテナの中）: bash summarize.sh /work/labs/r02/trace.txt
#
# 読む順番
#   前: examples/trace_events.sh（何を記録したか）
#   使われる: examples/run_observe.sh の最後
#
# 選び方:
#   1. containerd が clone した子が containerd-shim-runc-v2 を exec したら、それを根にする（最初の 1 つ）。
#      【観測】同じ時間に、別のコンテナ（別の shim）が起動していることがあったので、PID の子孫で選ぶ
#   2. 根から fork でたどれる PID（スレッドを含む）を、子孫として集める
#   3. 子孫の行と、dockerd の setns（ネットワークの namespace に入る）だけを出す
# 省くもの:
#   - スレッドを作る clone（flags に CLONE_THREAD = 0x10000）と、その fork の行（Go のランタイムがスレッドを増やすだけ）
#   - group_dead=false の exit（スレッドの終わり）
#   - 引数が 0 の seccomp（libseccomp が、カーネルの対応する機能を確かめる呼び出し）は、まとめて 1 行にする
set -u
awk '
function hexval(s,    i, c, v) {   # "0x50f00" → 331520（mawk にはビット演算と strtonum が無い）
    s = tolower(s); sub(/^0x/, "", s); v = 0
    for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)) - 1; v = v * 16 + c }
    return v
}
{
    line = $0; sub(/^ +/, "", line)
    split(line, f, " ")
    who = f[1]; pid = who; sub(/.*-/, "", pid)
    t = f[4]; sub(/:$/, "", t)
    match(line, / [0-9]+\.[0-9]+: /)                  # 時刻の後ろが、イベントの名前と中身
    ev = substr(line, RSTART + RLENGTH)               # 例 "sched_process_fork: comm=…"
}
/sched_process_fork:/ {
    match(ev, /child_pid=[0-9]+/); child = substr(ev, RSTART + 10, RLENGTH - 10)
    parent[child] = pid
    if (pid in D) D[child] = 1
    if (thread_pending[pid]) { delete thread_pending[pid]; next }
}
/sched_process_exec:/ && /containerd-shim-runc-v2/ && root == "" {
    if (parent[pid] != "") { root = pid; D[pid] = 1 }
}
/sys_clone\(/ {
    match(ev, /clone_flags: 0x[0-9a-f]+/); fl = substr(ev, RSTART + 13, RLENGTH - 13)
    if (int(hexval(fl) / 65536) % 2 == 1) { thread_pending[pid] = 1; next }   # CLONE_THREAD
}
/sched_process_exit:/ && /group_dead=false/ { next }
/dockerd-[0-9]+ / && /sys_setns/ { printf "%s  %-22s %s\n", t, who, ev; next }
!(pid in D) { next }
/sys_seccomp\(/ && /uargs: 0\)|uargs: 0x[0-9a-f]+\)/ && !/op: 1, flags: 4, uargs: 0x/ {
    probes[pid]++
    if (probes[pid] == 1) printf "%s  %-22s sys_seccomp ×n（libseccomp の機能の確かめ。引数の無い呼び出し）\n", t, who
    next
}
{ printf "%s  %-22s %s\n", t, who, ev }
' "$1"
