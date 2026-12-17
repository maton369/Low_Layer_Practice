#!/usr/bin/env bash
# asmfuncs.S をビルドしてテストする。コンテナ内で実行する:
#   docker compose run --rm lab bash 00_computer_systems/exercises/00-3-asm/run.sh
# -O0（変数がスタックに置かれる）と -O2（callee-saved レジスタに置かれる）の両方で確かめる。
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer"
for opt in -O0 -O2; do
  for cc in gcc clang; do
    printf -- '-- %s %s: ' "$cc" "$opt"
    "$cc" $flags $opt -o "$out/t" test_asmfuncs.c asmfuncs.S
    "$out/t"
  done
done

# テストが規約違反を検出できるかの確認: callee-saved の保存を省いた版（-DBROKEN_NO_SAVE）は失敗するはず。
echo "== 壊した版（x19〜x22 を保存しない）"
for opt in -O0 -O2; do
  printf -- '-- gcc %s: ' "$opt"
  gcc $flags $opt -DBROKEN_NO_SAVE -o "$out/b" test_asmfuncs.c asmfuncs.S
  if "$out/b" >"$out/log" 2>&1; then echo "検出できなかった（テストが通った）"; else echo "検出（exit=$?）"; grep -vE '^ *#[0-9]|^$|^ *0x' "$out/log" | head -4; fi
done
