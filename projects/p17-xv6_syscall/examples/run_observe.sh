#!/usr/bin/env bash
# docs/syscall_basics.md の観測（Linux 側。xv6 の解答は含まない）。
# 実行: docker compose run --rm lab bash projects/p17-xv6_syscall/examples/run_observe.sh
echo "===== 1. このコンテナのプロセスに掛かっている seccomp（システムコールの絞り込み）"
grep -E "Seccomp|NoNewPrivs" /proc/self/status
echo "===== 2. 絞り込まれているシステムコールの例: personality（gdb が ASLR を止めるのに使う）"
setarch "$(uname -m)" -R true && echo "setarch -R: 成功" || echo "setarch -R: 失敗（終了コード $?）"
echo "===== 3. システムコールの番号（aarch64 の Linux）。strace -X raw で番号のまま表示"
strace -X raw -e trace=openat,write,exit_group true 2>&1 | head -4
echo "===== 4. arm64 のシステムコールの入口（Linux 7.0 の arch/arm64/kernel/syscall.c）を取得"
mkdir -p /work/labs/oss/linux-7.0/arch/arm64/kernel
curl -fsSL --max-time 90 "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/arm64/kernel/syscall.c?h=v7.0" -o /work/labs/oss/linux-7.0/arch/arm64/kernel/syscall.c && wc -l /work/labs/oss/linux-7.0/arch/arm64/kernel/syscall.c
