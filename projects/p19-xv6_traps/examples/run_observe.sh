#!/usr/bin/env bash
# docs/traps_basics.md の観測（Linux 側。xv6 の解答は含まない）。
# 実行: docker compose run --rm lab bash projects/p19-xv6_traps/examples/run_observe.sh
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -O1 -fno-omit-frame-pointer"
gcc $flags frames.c -o "$out/frames" || exit 1
gcc $flags alarm.c -o "$out/alarm" || exit 1
echo "===== 1. フレームポインタの鎖（arm64）"
"$out/frames"
echo "----- gdb の bt（同じ所で止める）"
gdb -q -batch -ex "break walk" -ex run -ex bt "$out/frames" 2>&1 | grep -E "^#"
echo "===== 2. CPU 時間の時計でハンドラーを呼ぶ（SIGPROF）"
"$out/alarm"
echo "----- strace: ハンドラーの後に rt_sigreturn が呼ばれる"
strace -e trace=rt_sigreturn,setitimer -e signal=SIGPROF "$out/alarm" 2>&1 | grep -E "SIGPROF|rt_sigreturn|setitimer" | head -6
echo "===== 3. Linux 7.0 の arch/arm64/kernel/signal.c を取得"
mkdir -p /work/labs/oss/linux-7.0/arch/arm64/kernel
[ -f /work/labs/oss/linux-7.0/arch/arm64/kernel/signal.c ] || curl -fsSL --max-time 90 "https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/arm64/kernel/signal.c?h=v7.0" -o /work/labs/oss/linux-7.0/arch/arm64/kernel/signal.c
wc -l /work/labs/oss/linux-7.0/arch/arm64/kernel/signal.c
rm -rf "$out"
