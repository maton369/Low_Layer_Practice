#!/usr/bin/env bash
# in_release.sh: 修正のコミットが、各リリースのタグに入っているかを確かめる（v00 の道具。v01〜v12 で使う）。
#
# 使い方: in_release.sh <リポジトリ> <コミット> <タグ>...
# 出力（タグごとに 1 行）:
#   <タグ> 含む                                   コミットそのものが、タグの祖先にある
#   <タグ> 同じ差分の別のコミットを含む <ハッシュ>  cherry-pick などで、差分が同じ別のコミットがある
#   <タグ> 含まない
# 終了コード: 0 = 確かめ終えた、2 = タグかコミットが見つからない（黙って「含まない」にしない）
#
# なぜ 2 段で確かめるか:
#   1. git merge-base --is-ancestor <コミット> <タグ>: タグからたどれる履歴に、そのコミットがあるか。
#      本流のリリースはこれで分かる。
#   2. 古い版の枝への持ち込み（backport）は、cherry-pick で新しいコミットになり、ハッシュが変わる。
#      そこで、差分の指紋（git patch-id --stable。行番号や空白の違いを無視した差分のハッシュ）を比べる。
#      探す範囲は、コミットとタグの共通の祖先から、タグまで（枝で足されたコミットだけ）。
#   例: c4（修正）を v2 の枝に cherry-pick した c4' は、ハッシュは違うが patch-id が c4 と同じ
#
# 限界: 持ち込むときに差分を手で変えると、patch-id が変わり、見つからない（「含まない」になる）。
#       そのときは、コミットの説明の "cherry picked from commit" や、アドバイザリの記述で確かめる。
set -euo pipefail

if [ "$#" -lt 3 ]; then
  echo "使い方: $0 <リポジトリ> <コミット> <タグ>..." >&2
  exit 2
fi
repo=$1 commit=$2
shift 2
cd "$repo"

if ! full=$(git rev-parse --verify --quiet "$commit^{commit}"); then
  echo "コミットが見つからない: $commit" >&2
  exit 2
fi
for tag in "$@"; do
  if ! git rev-parse --verify --quiet "$tag^{commit}" > /dev/null; then
    echo "タグが見つからない: $tag" >&2
    exit 2
  fi
done

# 修正のコミットの差分の指紋（1 行目の 1 つ目の欄）
want=$(git show "$full" | git patch-id --stable | awk '{print $1}')

for tag in "$@"; do
  if git merge-base --is-ancestor "$full" "$tag"; then
    echo "$tag 含む"
    continue
  fi
  base=$(git merge-base "$full" "$tag" || true)
  range=$tag
  [ -n "$base" ] && range="$base..$tag"
  # 範囲の各コミットの差分を patch-id に通す。出力は「指紋 コミット」の行
  match=$(git log -p --no-merges "$range" | git patch-id --stable | awk -v w="$want" '$1 == w {print $2; exit}')
  if [ -n "$match" ]; then
    echo "$tag 同じ差分の別のコミットを含む ${match:0:12}"
  else
    echo "$tag 含まない"
  fi
done
