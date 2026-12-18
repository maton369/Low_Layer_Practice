#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p25-thread_pool の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -O1 -pthread -Iinclude -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter"
mutant() {
  local name=$1 from=$2 to=$3
  cp src/thread_pool.c "$work/pool.c"
  python3 - "$work/pool.c" "$from" "$to" <<'PY'
import sys
path, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path).read()
assert text.count(old) == 1, old
open(path, "w").write(text.replace(old, new))
PY
  cc $flags -fsanitize=address,undefined -o "$work/asan" "$work/pool.c" tests/test_pool.c &&
    clang $flags -fsanitize=thread -o "$work/tsan" "$work/pool.c" tests/test_pool.c || { echo "  ?? $name: ビルドできない"; return; }
  # 止まる誤り（join が終わらない）もあるので、それぞれに時間の上限を付ける
  timeout -k 2 30 "$work/asan" > "$work/log" 2>&1; local a=$?
  timeout -k 2 60 "$work/tsan" > "$work/tlog" 2>&1; local t=$?
  if [ "$a" -eq 0 ] && [ "$t" -eq 0 ] && ! grep -q ThreadSanitizer "$work/tlog"; then
    echo "  NG   $name: テストが通ってしまった"
  else
    local why
    why=$(grep -h -E "FAIL|WARNING: ThreadSanitizer" "$work/log" "$work/tlog" | head -2 | sed 's/^ *//' | cut -c1-60 | tr '\n' '/')
    [ "$a" -eq 124 ] || [ "$t" -eq 124 ] && why="$why（時間切れ: 止まった）"
    [ -z "$why" ] && why="異常終了（終了コード ASan $a、TSan $t。$(grep -h -m1 -oE 'ERROR: AddressSanitizer: [a-z-]+|runtime error: [^:]*' "$work/log" "$work/tlog" | head -1)）"
    echo "  OK   $name: $why"
  fi
}
mutant "仕事を mutex を持ったまま実行する" "    pthread_mutex_unlock(&pool->lock);
    // 仕事は mutex を放してから実行する。" "    // 仕事は mutex を放してから実行する。"
mutant "止めるときに broadcast でなく signal" "  if (pool->state == RUNNING) pool->state = DRAINING;
  // 眠っている全員（ワーカーと、満杯で待つ投入する人）を起こし、state を見直させる。
  // signal（1 人だけ）では足りない: 眠っている全員が、止まったことを知る必要がある。
  pthread_cond_broadcast(&pool->not_empty);" "  if (pool->state == RUNNING) pool->state = DRAINING;
  pthread_cond_signal(&pool->not_empty);"
mutant "取り出した後に not_full を signal しない" "    pthread_cond_signal(&pool->not_full);
    pthread_mutex_unlock(&pool->lock);" "    pthread_mutex_unlock(&pool->lock);"
mutant "待った後に止められたかを見ない" "  if (pool->state != RUNNING) {
    pthread_mutex_unlock(&pool->lock);
    return -1;
  }" ""
mutant "try_submit が満杯かを mutex なしで見る" "  pthread_mutex_lock(&pool->lock);
  while (pool->count == pool->capacity && pool->state == RUNNING) {" "  if (!wait_if_full && pool->count == pool->capacity) return 1;
  pthread_mutex_lock(&pool->lock);
  while (pool->count == pool->capacity && pool->state == RUNNING) {"
mutant "ワーカーの wait を while でなく if で囲む" "    while (pool->count == 0 && pool->state == RUNNING) pthread_cond_wait" "    if (pool->count == 0 && pool->state == RUNNING) pthread_cond_wait"
