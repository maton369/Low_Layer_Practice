#!/usr/bin/env bash
# docs/supervisor_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p23-supervisor/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
make -s supervisor || exit 1
out=$(mktemp -d)

echo "===== 1. このコンテナの PID 1 は何か"
echo "PID 1: $(tr '\0' ' ' < /proc/1/cmdline)"
echo "この観測のシェル: PID $$、親 $(awk '/^PPid/ {print $2}' /proc/$$/status)"

echo "===== 2. 孤児はどこに行くか（-s なし・あり）"
for flag in "" "-s"; do
  # 子の sh が孫 sleep 0.5 を残してすぐ終わる。0.2 秒後に、孫の親（PPid）を見る
  ./supervisor $flag -r no -- sh -c "(sleep 0.5 & echo \$! > $out/orphan); sleep 1" 2> "$out/err" &
  sup=$!
  sleep 0.2
  orphan=$(cat "$out/orphan")
  echo "監視役 $flag（PID $sup）: 孫 $orphan の親は $(awk '/^PPid/ {print $2}' /proc/$orphan/status)"
  sleep 0.6
  state=$(sed 's/.*) //' /proc/$orphan/stat 2>/dev/null | cut -d' ' -f1)
  echo "  孫が終わった後: ${state:-なし（回収された）}"
  wait $sup
done

echo "===== 3. self-pipe の動き（strace -f。aarch64 では poll は ppoll）"
strace -f -e trace=ppoll,write,read,wait4,kill,rt_sigreturn -e signal=SIGCHLD,SIGTERM \
  ./supervisor -r no -- "$PWD/build/helpers/fail" 3 2>&1 | grep -v -E "^\+\+\+|exited with|resumed>" | grep -E "ppoll|write\((3|4)|read\((3|4)|wait4|SIGCHLD|rt_sigreturn|write\(2" | head -12

echo "===== 4. tini 0.19.0 の src/tini.c を取得（PID 1 の init）"
mkdir -p /work/labs/oss/tini-0.19.0
[ -f /work/labs/oss/tini-0.19.0/tini.c ] || curl -fsSL --max-time 60 https://raw.githubusercontent.com/krallin/tini/v0.19.0/src/tini.c -o /work/labs/oss/tini-0.19.0/tini.c
wc -l /work/labs/oss/tini-0.19.0/tini.c
rm -rf "$out"
