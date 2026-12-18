#!/usr/bin/env bash
# p15-strace のテスト。テスト用の子（tests/progs/）を ft_strace とシステムの strace の両方で追跡し、出力を比べる。
# 使い方: tests/run_tests.sh <ft_strace> <progs のあるディレクトリ>
set -u
ft=$(realpath "$1") progs=$(realpath "$2")
work=$(mktemp -d)
pass=0 fail=0
trap 'rm -rf "$work"' EXIT
cd "$work" || exit 1

ok() { pass=$((pass + 1)); echo "  OK   $1"; }
ng() { fail=$((fail + 1)); echo "  FAIL $1"; shift; for f in "$@"; do head -12 "$f" | sed 's/^/    | /'; done; }

# trace <ft|strace> <出力> <引数…>: 追跡し、標準エラーを出力に、終了コードを st に入れる
trace() {
  local who=$1 out=$2; shift 2
  if [ "$who" = ft ]; then timeout -k 2 20 "$ft" "$@" > /dev/null 2> "$out"; st=$?
  else timeout -k 2 20 strace "$@" > /dev/null 2> "$out"; st=$?; fi
}

# 1. basic: プログラムの本体のシステムコール（write・openat・read・close・unlinkat）の行が、strace と 1 行ずつ同じ。
#    動的リンカー（ld.so）がライブラリを開く・読む行も含む（"\177ELF…" の書き方まで同じであること）
trace ft ft1 "$progs/basic"; ft_st=$st
trace strace st1 "$progs/basic"
pick() { grep -E '^(write|openat|read|close|unlinkat)\(' "$1"; }
pick ft1 > ft1.pick; pick st1 > st1.pick
if [ "$ft_st" -eq 3 ] && [ -s st1.pick ] && cmp -s ft1.pick st1.pick; then
  ok "basic: 本体の $(wc -l < st1.pick) 行が strace と同じ（exit=$ft_st）"
else
  diff st1.pick ft1.pick > diff1; ng "basic: 本体の行が strace と同じ（exit=$ft_st）" diff1
fi

# 2. basic: システムコールの名前の並びが、全体で strace と同じ（引数は見ない）。
#    mmap・munmap・mprotect は除く: 動的リンカーがライブラリを境目にそろえて置くとき、番地のランダム化（ASLR）で
#    選ばれた番地しだいで、余った部分を munmap する回数が変わる【観測（2 回目の実行で munmap が 1 つ多かった）
#    【推測（原因）】】。このコンテナでは ASLR を止められない（p17 の seccomp。setarch -R が拒否される）
names() { grep -oE '^[a-z_0-9]+\(' "$1" | grep -v -E '^(mmap|munmap|mprotect)\('; }
names ft1 > ft1.names; names st1 > st1.names
if cmp -s ft1.names st1.names; then ok "basic: 名前の並び $(wc -l < st1.names) 個が strace と同じ"
else diff st1.names ft1.names > diff2; ng "basic: 名前の並びが strace と同じ" diff2; fi

# 3. basic: 終わりの 2 行（exit_group の " = ?" と "+++ exited with 3 +++"）
if tail -2 ft1 | diff -q - <(tail -2 st1) > /dev/null; then ok "basic: 終わりの 2 行が同じ"
else tail -2 ft1 > t3; ng "basic: 終わりの 2 行が同じ" t3; fi

# 4. signals: シグナルの配達と、シグナルでの終わり（128 + 15）
trace ft ft4 "$progs/signals"; ft_st=$st
if grep -q '^--- SIGUSR1 ' ft4 && grep -q '^+++ killed by SIGTERM +++$' ft4 && [ "$ft_st" -eq 143 ]; then
  ok "signals: SIGUSR1 を書いて渡し、SIGTERM で終わる（exit=$ft_st）"
else ng "signals（exit=$ft_st）" ft4; fi
# ハンドラが動いた（シグナルを握りつぶしていない）: 子が "got" を書いた write の行がある
if grep -qE '^write\(1, "got\\n", 4\) += 4$' ft4; then ok "signals: 渡したシグナルでハンドラが動く"
else ng "signals: 渡したシグナルでハンドラが動く" ft4; fi

# 5. -c: 回数とエラーの列が strace -c と同じ（時間の列は意味が違うので比べない。src/stats.c）
trace ft ft5 -c "$progs/basic"
trace strace st5 -c "$progs/basic"
# total の行は比べない（mmap・munmap の回数が実行ごとに変わるため。2 と同じ理由）
cols() { awk '$NF ~ /^(write|openat|read|close)$/ { if (NF == 6) print $NF, $4, $5; else print $NF, $4, 0 }' "$1" | sort; }
cols ft5 > ft5.cols; cols st5 > st5.cols
if [ -s st5.cols ] && cmp -s ft5.cols st5.cols; then ok "-c: 回数とエラーが strace -c と同じ（$(tr '\n' ' ' < st5.cols)）"
else diff st5.cols ft5.cols > diff5; ng "-c: 回数とエラーが strace -c と同じ" diff5; fi

# 6. -f: fork した子の write も、[pid N] 付きで見える。子の pid は、親の clone の戻り値と同じ
trace ft ft6 -f "$progs/forker"
child=$(grep -oE '^\[pid +[0-9]+\] clone\(.*\) = [0-9]+' ft6 | grep -oE '[0-9]+$' | head -1)
if [ -n "$child" ] && grep -qE "^\[pid +$child\] write\(1, \"child\\\\n\", 6\) += 6$" ft6 && grep -qE 'write\(1, "parent\\n", 7\) += 7' ft6; then
  ok "-f: 子（pid $child）の write が見える"
else ng "-f: 子の write が見える（子 [$child]）" ft6; fi

# 7. -f なし: 子の write は見えない（親だけを追う）
trace ft ft7 "$progs/forker"
if ! grep -q '"child\\n"' ft7 && grep -q '"parent\\n"' ft7; then ok "-f なし: 子は追わない"
else ng "-f なし: 子は追わない" ft7; fi

# 8. 引数の誤り
"$ft" > /dev/null 2>&1; [ $? -ne 0 ] && ok "コマンドなしは失敗" || ng "コマンドなしは失敗"
"$ft" /nonexistent/cmd > /dev/null 2>&1; st=$?; [ "$st" -eq 127 ] && ok "exec の失敗は 127" || ng "exec の失敗は 127（$st）"

echo "p15-strace: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
