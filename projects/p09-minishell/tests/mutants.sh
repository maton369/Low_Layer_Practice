#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（make test の後に、p09-minishell の中で）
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
  cc $flags -I"$work/src" -o "$work/sup" "$work"/src/*.c || { echo "  ?? $name: ビルドできない"; return; }
  if timeout 300 tests/run_tests.sh "$work/sup" > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c FAIL "$work/log") 項目で失敗 → $(grep FAIL "$work/log" | head -2 | sed 's/^ *FAIL //' | tr '\n' '/')"
  fi
}
mutant "親が pipe の書く側を閉じない" exec.c "    if (pipe_fds[1] >= 0) close(pipe_fds[1]);
    previous_read" "    previous_read"
mutant "組み込みをいつも子で実行する" exec.c "  if (is_single_builtin(sh, pipeline)) {" "  if (0 && is_single_builtin(sh, pipeline)) {"
mutant "子のシグナルを既定に戻さない" exec.c "  signals_for_child();
  if (apply_redirections" "  if (apply_redirections"
mutant "here document の引用符を無視して展開する" parser.c "r->heredoc_expand = strchr(target, '\\'') == NULL && strchr(target, '\"') == NULL;" "r->heredoc_expand = 1;"
mutant "単語分割をしない" expand.c "if (split && (*value == ' '" "if (0 && (*value == ' '"
mutant "\$? を最後のコマンドでなく最初のコマンドにする" exec.c "if (i == pipeline->count - 1) status" "if (i == 0) status"
