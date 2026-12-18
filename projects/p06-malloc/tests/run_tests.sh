#!/usr/bin/env bash
# p06-malloc のテスト。単体のテストと、システムのコマンドを LD_PRELOAD で動かした結果の比較。
# 使い方: tests/run_tests.sh <libft_malloc.so> <test_malloc>
set -u
lib=$(realpath "$1") tbin=$2
fail=0
echo "== 単体のテスト"
LD_PRELOAD=$lib timeout 60 "$tbin" || fail=1

echo "== システムのコマンド（出力が LD_PRELOAD なしと同じか）"
for cmd in "ls -la /usr/bin" "sort -n /etc/services" "sed -e s/a/b/g /etc/services" "awk '{n+=length} END{print n}' /etc/services"; do
  want=$(sh -c "$cmd" 2>&1)
  got=$(LD_PRELOAD=$lib timeout 30 sh -c "$cmd" 2>&1); st=$?
  if [ "$st" -eq 0 ] && [ "$got" = "$want" ]; then echo "  OK   $cmd"; else echo "  FAIL $cmd (exit=$st)"; fail=1; fi
done
exit $fail
