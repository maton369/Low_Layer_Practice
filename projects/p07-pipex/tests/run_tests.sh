#!/usr/bin/env bash
# p07-pipex のテスト。同じ引数で、pipex とシェル（bash）の出力ファイルの内容・終了コードを比べる。
# 使い方: tests/run_tests.sh <pipex> [bonus]
set -u
px=$(realpath "$1")
bonus=${2:-}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
pass=0 fail=0

printf 'apple\nbanana\ncherry\napple pie\n' > in.txt
seq 1 100000 > big.txt
printf 'secret\n' > noperm.txt; chmod 000 noperm.txt
printf '#!/bin/sh\necho should-not-run\n' > noexec.sh; chmod 644 noexec.sh

# case <名前> <入力> <cmd1> <cmd2>
case_() {
  local name=$1 in=$2 c1=$3 c2=$4
  rm -f got.out want.out
  timeout 10 "$px" "$in" "$c1" "$c2" got.out 2>/dev/null; local gs=$?
  bash -c "< \"$in\" $c1 | $c2 > want.out" 2>/dev/null; local ws=$?
  if [ "$gs" = "$ws" ] && cmp -s got.out want.out; then pass=$((pass + 1)); else
    fail=$((fail + 1)); echo "  FAIL $name: exit got=$gs want=$ws"; diff <(head -3 want.out 2>/dev/null) <(head -3 got.out 2>/dev/null) | sed 's/^/    /'; fi
}

case_ "grep と wc" in.txt "grep apple" "wc -l"
case_ "cat と sort" in.txt "cat" "sort -r"
case_ "大きな入力（pipe の容量を超える）" big.txt "cat" "tail -n 2"
case_ "入力ファイルがない（cmd2 は動く）" nofile.txt "cat" "echo still-runs"
case_ "cmd1 が見つからない" in.txt "nosuchcmd123" "wc -l"
case_ "cmd2 が見つからない（127）" in.txt "cat" "nosuchcmd123"
case_ "cmd2 に実行権がない（126）" in.txt "cat" "./noexec.sh"
case_ "絶対パスのコマンド" in.txt "/bin/cat" "/usr/bin/head -n 1"
case_ "読めない入力ファイル" noperm.txt "cat" "wc -c"
case_ "cmd2 が先に終わる（SIGPIPE）" big.txt "cat" "head -n 1"

# 出力ファイルに書けない
mkdir -p ro && chmod 555 ro
timeout 10 "$px" in.txt cat cat ro/out.txt 2>/dev/null; gs=$?
bash -c "< in.txt cat | cat > ro/out.txt" 2>/dev/null; ws=$?
[ "$gs" = "$ws" ] && pass=$((pass + 1)) || { fail=$((fail + 1)); echo "  FAIL 出力ファイルに書けない: exit got=$gs want=$ws"; }

# 子プロセスを残さない・fd を漏らさない（02-1 の Investigate）: 入力が終わったら pipex は終わる
start=$(date +%s%N)
timeout 5 "$px" in.txt "sleep 0" "cat" got.out 2>/dev/null; st=$?
ms=$(( ($(date +%s%N) - start) / 1000000 ))
[ "$st" -ne 124 ] && pass=$((pass + 1)) || { fail=$((fail + 1)); echo "  FAIL 終わらない（pipe の書き込み側を閉じ忘れていないか）"; }

if [ "$bonus" = bonus ]; then
  rm -f got.out want.out
  "$px" in.txt "cat" "grep a" "sort" "uniq -c" got.out 2>/dev/null; gs=$?
  bash -c "< in.txt cat | grep a | sort | uniq -c > want.out"; ws=$?
  [ "$gs" = "$ws" ] && cmp -s got.out want.out && pass=$((pass + 1)) || { fail=$((fail + 1)); echo "  FAIL 発展: 4 つのコマンド"; }
  printf 'old\n' > got.out; printf 'old\n' > want.out
  printf 'one\ntwo\nEOF\nthree\n' | "$px" here_doc EOF "cat" "wc -l" got.out 2>/dev/null; gs=$?
  printf 'one\ntwo\n' | bash -c "cat | wc -l >> want.out"; ws=$?
  [ "$gs" = "$ws" ] && cmp -s got.out want.out && pass=$((pass + 1)) || { fail=$((fail + 1)); echo "  FAIL 発展: here_doc（追記）"; }
fi

echo "p07-pipex: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
