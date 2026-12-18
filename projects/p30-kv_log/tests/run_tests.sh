#!/usr/bin/env bash
# p30-kv_log のテスト: clippy、cargo test、書いている途中で kill -9 しても「ok」を返した書き込みが残るか。
# 使い方: tests/run_tests.sh（p30-kv_log の中で。make test から）
set -u
cd "$(dirname "$0")/.." || exit 1
status=0
echo "--- cargo clippy -- -D warnings"
cargo clippy --quiet --all-targets -- -D warnings || status=1
echo "--- cargo test"
if cargo test --quiet --release > "${TMPDIR:-/tmp}/kvlog-test.log" 2>&1; then
  grep -E "^test result: ok\. [1-9]" "${TMPDIR:-/tmp}/kvlog-test.log"
else
  grep -E "panicked|FAILED|failed" "${TMPDIR:-/tmp}/kvlog-test.log" | head -10; echo "  FAIL cargo test"; status=1
fi
cargo build --quiet --release || exit 1
bin=${CARGO_TARGET_DIR:-target}/release/kvlog
[ -x "$bin" ] || { echo "  FAIL バイナリがない: $bin"; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "--- 書いている途中で kill -9（10 回ずつ。止める時刻をずらす）"
for mode in sync no-sync; do
  flag=$([ $mode = no-sync ] && echo --no-sync)
  bad=0 torn=0 extra=0 total=0
  for i in $(seq 1 10); do
    dir="$work/$mode-$i"
    "$bin" "$dir" load 1000000 $flag > "$work/out" 2>&1 & pid=$!
    sleep "0.$((RANDOM % 4 + 1))"
    kill -9 $pid; wait $pid 2>/dev/null
    acked=$(awk '/^ok/ {n = $2 + 1} END {print n + 0}' "$work/out")
    total=$((total + acked))
    # 1 回目に開く: 最後の切れたレコードがあれば、ここで切り捨てる（stats の最後の数が、切り捨てたバイト数）
    read -r keys t1 < <("$bin" "$dir" stats | awk '{print $2, $NF}')
    [ "$t1" -gt 0 ] && torn=$((torn + 1))
    # ok を書く前に止まった put が、1 つ残っていることがある（put は戻ったが、ok を書く前に止まった）
    [ "$keys" -gt "$acked" ] && extra=$((extra + 1))
    # ok を返した分が、全部あるか
    if ! "$bin" "$dir" check "$acked" 2> "$work/err"; then bad=$((bad + 1)); cat "$work/err"; fi
    # 2 回目に開いたときは、もう切り捨てない
    t2=$("$bin" "$dir" stats | awk '{print $NF}')
    [ "$t2" = 0 ] || { echo "  FAIL 2 回目に開いても切り捨てが起きた（$t2）"; bad=$((bad + 1)); }
  done
  if [ "$bad" = 0 ]; then
    echo "  OK   $mode: 10 回とも、ok を返した書き込み（合計 $total）が全部残った（途中で切れたレコードを切り捨てた回 $torn、ok の前の 1 つが残った回 $extra）"
  else
    echo "  FAIL $mode: $bad 回、ok を返した書き込みが失われた"; status=1
  fi
done

echo "--- 命令"
d="$work/cli"
"$bin" "$d" put a 1 && "$bin" "$d" put a 2 && "$bin" "$d" put b 3 && "$bin" "$d" del b
[ "$("$bin" "$d" get a)" = 2 ] && ! "$bin" "$d" get b > /dev/null && echo "  OK   put・get・del（開き直しをまたいで）" || { echo "  FAIL put・get・del"; status=1; }
"$bin" "$d" compact > /dev/null && [ "$("$bin" "$d" get a)" = 2 ] && echo "  OK   compact の後も読める" || { echo "  FAIL compact"; status=1; }

[ "$status" -eq 0 ] && echo "p30-kv_log: all passed" || echo "p30-kv_log: FAILED"
exit $status
