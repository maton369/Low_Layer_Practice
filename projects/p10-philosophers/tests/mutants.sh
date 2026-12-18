#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p10-philosophers の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -O1 -pthread -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter"
mutant() {
  local name=$1 file=$2 from=$3 to=$4
  rm -rf "$work/src"; cp -r src "$work/src"
  python3 - "$work/src/$file" "$from" "$to" <<'PY'
import sys
path, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path).read()
assert text.count(old) == 1, old
open(path, "w").write(text.replace(old, new))
PY
  cc $flags -I"$work/src" -o "$work/philo" "$work"/src/*.c && cc $flags -fsanitize=thread -I"$work/src" -o "$work/philo_tsan" "$work"/src/*.c \
    || { echo "  ?? $name: ビルドできない"; return; }
  if timeout 300 tests/run_tests.sh "$work/philo" "$work/philo_tsan" > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c FAIL "$work/log") 項目で失敗 → $(grep FAIL "$work/log" | head -2 | sed 's/^ *FAIL //' | cut -c1-70 | tr '\n' '/')"
  fi
}
mutant "全員が左のフォークを先に取る（順番を付けない）" table.c "    p->first = &t->forks[left < right ? left : right];
    p->second = &t->forks[left < right ? right : left];" "    p->first = &t->forks[left];
    p->second = &t->forks[right];"
mutant "食べ始めの時刻を meal_lock で守らない" philosopher.c "  pthread_mutex_lock(&p->meal_lock);
  p->last_meal = elapsed_ms(t);
  pthread_mutex_unlock(&p->meal_lock);" "  p->last_meal = elapsed_ms(t);"
mutant "死んだと書いた後も止めない" monitor.c "  t->stopped = 1;
  pthread_mutex_unlock(&t->print_lock);" "  if (dead == NULL) t->stopped = 1;
  pthread_mutex_unlock(&t->print_lock);"
mutant "見張りが 20 ms ごとにしか見ない" monitor.c "    nap_us(1000);" "    nap_us(20000);"
mutant "奇数のとき考える時間で待たない" philosopher.c "      if (think > 0) sleep_ms(t, think / 2);" "      (void)think;"
