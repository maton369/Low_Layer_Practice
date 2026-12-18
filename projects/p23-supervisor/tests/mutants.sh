#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（make test の後に、p23-supervisor の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -O1 -Wno-unused-function -Wno-unused-variable"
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
  cc $flags -I"$work/src" -o "$work/sup" "$work"/src/*.c || { echo "  ?? $name: ビルドできない"; return; }
  if timeout 120 tests/run_tests.sh "$work/sup" build/helpers > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c FAIL "$work/log") 項目で失敗 → $(grep FAIL "$work/log" | head -2 | sed 's/^ *FAIL //' | tr '\n' '/')"
  fi
}
mutant "回収しない" main.c "pid_t pid = waitpid(-1, &wait_status, WNOHANG);" "pid_t pid = 0; (void)wait_status;"
mutant "subreaper にならない" main.c "prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) != 0" "0"
mutant "グループでなく子だけに SIGTERM" main.c "kill(-st->child_pid, SIGTERM);" "kill(st->child_pid, SIGTERM);"
mutant "SIGKILL を送らない" main.c "kill(-st->child_pid, SIGKILL);" "(void)0;"
mutant "再起動の回数を数えない" main.c "st->restarts++;" "(void)0;"
mutant "pipe を CLOEXEC にしない" selfpipe.c "return fcntl(fd, F_SETFD, FD_CLOEXEC);" "return 0;"
