#!/usr/bin/env bash
# p10-philosophers のテスト。philo を動かし、ログを tests/check_log.py で確かめる。
# 使い方: tests/run_tests.sh <philo> [<TSan 付きの philo>]
set -u
philo=$(realpath "$1")
tsan=${2:-}
here=$(dirname "$(realpath "$0")")
work=$(mktemp -d)
pass=0 fail=0
trap 'rm -rf "$work"' EXIT

# run <名前> <制限秒> <check_log の追加の引数> -- <philo の引数…>
run() {
  local name=$1 limit=$2 extra=$3; shift 4
  timeout -k 2 "$limit" "$philo" "$@" > "$work/log" 2> "$work/err"; local st=$?
  local result
  if [ "$st" -ne 0 ]; then
    fail=$((fail + 1)); echo "  FAIL $name: 終了コード $st（124 は時間切れ）"; tail -3 "$work/log" | sed 's/^/    | /'; return
  fi
  if result=$(python3 "$here/check_log.py" "$1" "$2" "$work/log" $extra); then
    pass=$((pass + 1)); echo "  OK   $name（$result）"
  else
    fail=$((fail + 1)); echo "  FAIL $name: $result"; tail -4 "$work/log" | sed 's/^/    | /'
  fi
}

run "1 人: フォーク 1 本で死ぬ"            5  "--expect-death"                 -- 1 800 200 200
run "4 人・死ぬ設定"                        5  "--expect-death"                 -- 4 310 200 100
run "5 人・余裕あり・7 回"                  20 "--expect-no-death --must-eat 7" -- 5 800 200 200 7
# 「死なないはず」の設定の余裕は 50 ms にする。計算上は 10 ms（4 410 200 200 など）でも死なないが、この環境では
# 眠りの遅れが、まれに 15〜44 ms になり（examples/jitter.c。ホストのスワップが 9 割を超えていたとき）、10 ms の余裕では
# ときどき死んだ【観測（docs/philo_basics.md 4 節）】
run "4 人・余裕 50 ms（450）・10 回"        20 "--expect-no-death --must-eat 10" -- 4 450 200 200 10
run "5 人・奇数で余裕 50 ms（650）・10 回"  20 "--expect-no-death --must-eat 10" -- 5 650 200 200 10
run "2 人・余裕 50 ms（450）・5 回"         20 "--expect-no-death --must-eat 5" -- 2 450 200 200 5
run "50 人・3 回"                           20 "--expect-no-death --must-eat 3" -- 50 800 200 200 3
run "3 人・死ぬ設定（食べる 300 > 死ぬ 200）" 5 "--expect-death"                -- 3 200 300 100
# デッドロックを起こしやすい設定: 食べる・眠るが 1 ms で、偶数番の遅れ（食べる時間の半分）は 0 ms になり、取り合いの
# 回数がとても多い。フォークに順番がなければ、いつか全員が 1 本目を持ったまま止まり、誰かが死ぬ。
# 時間をずらすだけの対策は、起きにくくするだけで、起きないことの保証にならない（docs/philo_basics.md 2 節）
run "5 人・速い（1 ms）・300 回（デッドロックしない）" 30 "--expect-no-death --must-eat 300" -- 5 800 1 1 300
# 2 人なら、2 人とも左を取るだけで輪ができる。順番のない版は、試した 3 回とも止まった（5 人では 3 回中 1 回、200 人では 0 回）
# 【観測（docs/philo_basics.md 2 節）】
run "2 人・速い（1 ms）・2000 回（デッドロックしない）" 30 "--expect-no-death --must-eat 2000" -- 2 800 1 1 2000

# 引数の誤り: 1 で終わり、何も書かない
for args in "" "0 800 200 200" "4 800 200" "4 800 abc 200" "4 -5 200 200" "4 800 200 200 0"; do
  out=$("$philo" $args 2>/dev/null); st=$?
  if [ "$st" -eq 1 ] && [ -z "$out" ]; then pass=$((pass + 1)); else fail=$((fail + 1)); echo "  FAIL 引数 [$args] で終了コード $st"; fi
done
echo "  OK   引数の誤り 6 通り（の失敗の数を上に表示）"

# TSan: データ競合がない（TSan は、守られていない共有の読み書きを、実行しながら見つける）
if [ -n "$tsan" ]; then
  timeout -k 2 30 "$tsan" 5 800 200 200 5 > /dev/null 2> "$work/tsan"; st=$?
  if [ "$st" -eq 0 ] && ! grep -q "ThreadSanitizer" "$work/tsan"; then pass=$((pass + 1)); echo "  OK   TSan: データ競合の報告なし"
  else fail=$((fail + 1)); echo "  FAIL TSan（終了コード $st）"; head -12 "$work/tsan" | sed 's/^/    | /'; fi
fi

echo "p10-philosophers: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
