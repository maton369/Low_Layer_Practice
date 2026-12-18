#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# この環境で結果が変わらないため外した誤り（docs/strace_basics.md 6 節）: execve の前の止まりも書く、
# -f の子の最初の SIGSTOP を渡す。
# 使い方: tests/mutants.sh（make test の後に、p15-strace の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -O1 -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter"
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
  cc $flags -I"$work/src" -Ibuild -o "$work/sup" "$work"/src/*.c || { echo "  ?? $name: ビルドできない"; return; }
  if timeout 300 tests/run_tests.sh "$work/sup" build/progs > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c FAIL "$work/log") 項目で失敗 → $(grep FAIL "$work/log" | head -2 | sed 's/^ *FAIL //' | tr '\n' '/')"
  fi
}
mutant "入口と出口を区別しない" trace.c "if (info.op == PTRACE_SYSCALL_INFO_ENTRY) {" "if (0) {"
mutant "シグナルを子に渡さない" trace.c "      deliver = stop_signal;" "      deliver = 0;"
mutant "execve を、イベントでなく SIGTRAP で知らせてもらう（TRACEEXEC なし）" trace.c "PTRACE_O_TRACESYSGOOD | PTRACE_O_TRACEEXEC | PTRACE_O_EXITKILL" "PTRACE_O_TRACESYSGOOD | PTRACE_O_EXITKILL"
mutant "8 進をいつも 3 桁にする" format.c "add(out, next_is_digit ? \"\\\\%03o\" : \"\\\\%o\", c);" "add(out, \"\\\\%03o\", c);"
mutant "32 バイトで切らない" format.c "#define STRING_LIMIT 32" "#define STRING_LIMIT 64"
