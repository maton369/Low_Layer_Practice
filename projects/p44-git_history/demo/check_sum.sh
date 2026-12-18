#!/usr/bin/env bash
# git bisect run が使う判定。終了コード 0 = 良い、1〜124 = 悪い、125 = 判定できない（飛ばす）。
cc -o /tmp/sum sum.c 2>/dev/null || exit 125
[ "$(/tmp/sum 10)" = 55 ]
