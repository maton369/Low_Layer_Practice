#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# この環境で結果が変わらないため外した誤り（docs/loop_basics.md 6 節）: accept を 1 回ずつにする
# （レベルトリガなので、残りの接続は次の周でまた知らされる。エッジトリガなら取りこぼす）、
# タイマーの中で足したタイマーを同じ周で呼ぶ（now を周の始めに 1 回だけ読むので、時計が 1 ms 進めば抜ける）。
# 使い方: tests/mutants.sh（p26-event_loop の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -O1 -Iinclude -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter"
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
  cc $flags -o "$work/test_loop" "$work/src/event_loop.c" tests/test_loop.c &&
    cc $flags -o "$work/echo_server" "$work/src/event_loop.c" "$work/src/echo_server.c" || { echo "  ?? $name: ビルドできない"; return; }
  if timeout 300 tests/run_tests.sh "$work/test_loop" "$work/echo_server" > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c FAIL "$work/log") 項目で失敗 → $(grep FAIL "$work/log" | head -2 | sed 's/^ *FAIL //' | cut -c1-50 | tr '\n' '/')"
  fi
}
mutant "背圧で読みを止めない" echo_server.c "  if (c->out_len >= HIGH_WATER || c->peer_closed) c->reading = 0;" "  if (c->peer_closed) c->reading = 0;"
mutant "書きをいつも見張る" echo_server.c "(c->out_len > 0 ? LOOP_WRITE : 0)" "LOOP_WRITE"
mutant "エッジトリガにする" event_loop.c "  ev.events = ((w->events & LOOP_READ) ? EPOLLIN : 0)" "  ev.events = EPOLLET | ((w->events & LOOP_READ) ? EPOLLIN : 0)"
mutant "events 0 でも epoll から外さない" event_loop.c "  if (w->events == 0) {
    if (w->in_epoll" "  if (0) {
    if (w->in_epoll"
