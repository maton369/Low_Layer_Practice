#!/usr/bin/env bash
# 00-2 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab 00_computer_systems/experiments/00-2/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"; uname -m; go version; gcc --version | head -1; clang --version | head -1

echo; echo "== Go"
(cd go && go run .)

echo; echo "== Go の FMA: arch ごとのアセンブリ（mulAdd）"
for target in "arm64 -" "amd64 v1" "amd64 v3"; do
  set -- $target
  printf -- '-- GOARCH=%s GOAMD64=%s: ' "$1" "$2"
  (cd go && GOARCH=$1 GOAMD64=${2/-/v1} go build -gcflags=-S -o /dev/null . 2>&1) \
    | sed -n '/main.mulAdd STEXT/,/RET/p' | grep -oE '\b(FMADD[A-Z]*|FMSUB[A-Z]*|VFMADD[0-9A-Z]*|FMULD|FADDD|MULSD|ADDSD)\b' | tr '\n' ' '
  echo
done

echo; echo "== C の FMA 縮約（-O2）"
for cc in gcc clang; do
  for std in c17 gnu17; do
    "$cc" -O2 -std=$std -o "$out/fma" c/fma.c -lm
    printf -- '-- %-5s -std=%-6s: %s | ' "$cc" "$std" "$("$out/fma")"
    "$cc" -O2 -std=$std -S -o - c/fma.c | sed -n '/^mul_add:/,/ret/p' | grep -oE '\b(fmadd|fmul|fadd|fnmsub|fmsub)\b' | tr '\n' ' '
    echo
  done
done

echo; echo "== C の範囲外キャスト"
for cc in gcc clang; do
  for san in "" "-fsanitize=undefined" "-fsanitize=float-cast-overflow"; do
    "$cc" -O0 $san -o "$out/cast" c/cast.c 2>/dev/null || { echo "-- $cc $san: コンパイル不可"; continue; }
    printf -- '-- %-5s %-32s: ' "$cc" "${san:-(なし)}"
    "$out/cast" 2>&1 | sed 's|^.*/c/|c/|' | tr '\n' ' '; echo
  done
done

echo; echo "== Rust"
(cd rust && cargo run -q --release 2>&1)
