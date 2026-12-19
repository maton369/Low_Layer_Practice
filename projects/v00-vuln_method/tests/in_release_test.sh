#!/usr/bin/env bash
# tools/in_release.sh のテスト。練習用の小さなリポジトリを一時ディレクトリに作り、期待する出力と比べる。
#
# 作る履歴（v2.1 の枝には、修正を cherry-pick で持ち込む。ハッシュは変わり、差分は同じ）:
#
#   c1 ── c2(問題) ── c3 ── c4(修正) ── c5
#   v1    v2                            v3
#          └── b1 ── c4'(修正の cherry-pick)
#                    v2.1
#
# 期待:
#   v1   含まない（修正より前）
#   v2   含まない
#   v3   含む（修正のコミットそのものが祖先）
#   v2.1 同じ差分の別のコミットを含む（c4'）
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
tool="$here/tools/in_release.sh"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fail=0

cd "$work"
git init -q -b main repo
cd repo
git config user.name test
git config user.email test@example.invalid
commit() { printf '%s\n' "$2" >> "$1"; git add "$1"; git commit -qm "$3"; }

commit a.c "int x;" "c1"; git tag v1
commit a.c "bug();" "c2 introduce bug"; git tag v2
commit b.c "other();" "c3"
commit fix.c "check();" "c4 fix"
fix=$(git rev-parse HEAD)
commit b.c "more();" "c5"; git tag v3
git checkout -q -b branch v2
commit c.c "branch_only();" "b1"
git cherry-pick -x "$fix" > /dev/null
pick=$(git rev-parse HEAD)
git tag v2.1
git checkout -q main

expect() {
  local name=$1 want=$2 got
  got=$(printf '%s\n' "$out" | grep "^$name " || true)
  if [ "$got" != "$want" ]; then
    echo "FAIL: $name"
    echo "  want: $want"
    echo "  got:  $got"
    fail=1
  fi
}

out=$("$tool" . "$fix" v1 v2 v3 v2.1)
expect v1 "v1 含まない"
expect v2 "v2 含まない"
expect v3 "v3 含む"
expect v2.1 "v2.1 同じ差分の別のコミットを含む ${pick:0:12}"

# 存在しないタグ・コミットは、終了コード 2 で知らせる（黙って「含まない」にしない）
if "$tool" . "$fix" no-such-tag > /dev/null 2>&1; then
  echo "FAIL: 存在しないタグで成功した"; fail=1
else
  rc=$?; [ "$rc" -eq 2 ] || { echo "FAIL: 存在しないタグの終了コード $rc（期待 2）"; fail=1; }
fi
if "$tool" . 0123456789abcdef0123456789abcdef01234567 v1 > /dev/null 2>&1; then
  echo "FAIL: 存在しないコミットで成功した"; fail=1
else
  rc=$?; [ "$rc" -eq 2 ] || { echo "FAIL: 存在しないコミットの終了コード $rc（期待 2）"; fail=1; }
fi

if [ "$fail" -eq 0 ]; then echo "ok in_release_test"; fi
exit "$fail"
