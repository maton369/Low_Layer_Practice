#!/usr/bin/env bash
# p09-minishell のテスト。tests/cases/*.sh を、それぞれ新しい空のディレクトリで bash と minishell に実行させ、
# 標準出力・終了コード・作られたファイル（名前と中身）を比べる。標準エラーの文言は比べない（「bash: 」の部分や
# 行番号が違うため）が、bash が何か書いたときに minishell も何か書いたかだけを見る。
# 使い方: tests/run_tests.sh <minishell> [ケースの名前の一部]
set -u
shell=$(realpath "$1")
filter=${2:-}
cases_dir=$(realpath "$(dirname "$0")/cases")
work=$(mktemp -d)
pass=0 fail=0
trap 'rm -rf "$work"' EXIT

# run <シェル> <ケース> <出力先>: 空のディレクトリで、決まった環境だけを渡して実行する。fd 0 は /dev/null
# （スクリプトの行を、コマンドが標準入力として読んでしまわないように）。
run() {
  local sh=$1 case_file=$2 dest=$3
  mkdir -p "$dest/dir"
  ( cd "$dest/dir" && env -i PATH=/usr/bin:/bin HOME="$dest/dir" timeout -k 2 10 "$sh" "$case_file" \
      > "$dest/stdout" 2> "$dest/stderr" < /dev/null; echo $? > "$dest/status" )
  # 作られたファイル: 名前と中身を 1 つの一覧にする
  ( cd "$dest/dir" && find . -type f | sort | while read -r f; do echo "== $f"; cat "$f"; done ) > "$dest/files"
}

for case_file in "$cases_dir"/*.sh; do
  name=$(basename "$case_file" .sh)
  [ -n "$filter" ] && [[ "$name" != *"$filter"* ]] && continue
  # 両方を同じパス（$work/run）で動かす（$HOME と pwd の値をそろえる）。結果は別の場所に移す。
  rm -rf "$work/bash" "$work/mini" "$work/run"
  run bash "$case_file" "$work/run" && mv "$work/run" "$work/bash"
  run "$shell" "$case_file" "$work/run" && mv "$work/run" "$work/mini"
  problems=""
  cmp -s "$work/bash/stdout" "$work/mini/stdout" || problems+=" 標準出力"
  cmp -s "$work/bash/status" "$work/mini/status" || problems+=" 終了コード($(cat "$work/bash/status") と $(cat "$work/mini/status"))"
  cmp -s "$work/bash/files" "$work/mini/files" || problems+=" ファイル"
  if [ -s "$work/bash/stderr" ] && [ ! -s "$work/mini/stderr" ]; then problems+=" 標準エラーが空"; fi
  if [ -z "$problems" ]; then
    pass=$((pass + 1)); echo "  OK   $name"
  else
    fail=$((fail + 1)); echo "  FAIL $name:$problems"
    diff <(cat "$work/bash/stdout") <(cat "$work/mini/stdout") | head -8 | sed 's/^/    | /'
    diff "$work/bash/files" "$work/mini/files" | head -4 | sed 's/^/    f /'
    head -3 "$work/mini/stderr" | sed 's/^/    e /'
  fi
done

# 対話（端末）の動き: Ctrl-C・Ctrl-\・Ctrl-D。擬似端末（pty）の上で動かす。
if [ -z "$filter" ] || [[ "interactive" == *"$filter"* ]]; then
  if python3 "$(dirname "$0")/interactive.py" "$shell" > "$work/interactive" 2>&1; then
    pass=$((pass + 1)); echo "  OK   interactive（$(tail -1 "$work/interactive")）"
  else
    fail=$((fail + 1)); echo "  FAIL interactive"; sed 's/^/    | /' "$work/interactive" | tail -8
  fi
fi

echo "p09-minishell: $pass/$((pass + fail)) cases passed"
[ "$fail" -eq 0 ]
