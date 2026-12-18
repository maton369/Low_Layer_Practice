#!/usr/bin/env bash
# docs/strace_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p15-strace/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
make -s ft_strace || exit 1
out=$(mktemp -d)
flags="-std=c17 -Wall -Wextra -Werror -O1"
cc $flags examples/x7.c -o "$out/x7" && cc $flags examples/cost.c -o "$out/cost" || exit 1

echo "===== 1. arm64 の x7（入口・出口の印）"
"$out/x7"

echo "===== 2. 追跡の重さ（getppid を 100000 回）"
t() { local start end; start=$(date +%s%N); "$@" > /dev/null 2>&1; end=$(date +%s%N); echo $(( (end - start) / 1000000 )); }
for i in 1 2 3; do
  echo "回 $i: 追跡なし $(t "$out/cost") ms、ft_strace -c $(t ./ft_strace -c "$out/cost") ms、strace -c $(t strace -c "$out/cost") ms、strace -c -e trace=write $(t strace -c -e trace=write "$out/cost") ms、strace --seccomp-bpf -c -e trace=write $(t strace -f --seccomp-bpf -c -e trace=write "$out/cost") ms"
done

echo "===== 3. Linux 7.0 の arch/arm64/kernel/ptrace.c を取得"
mkdir -p /work/labs/oss/linux-7.0/arch/arm64/kernel
[ -f /work/labs/oss/linux-7.0/arch/arm64/kernel/ptrace.c ] || curl -fsSL --max-time 90 "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/arm64/kernel/ptrace.c?h=v7.0" -o /work/labs/oss/linux-7.0/arch/arm64/kernel/ptrace.c
wc -l /work/labs/oss/linux-7.0/arch/arm64/kernel/ptrace.c
rm -rf "$out"
