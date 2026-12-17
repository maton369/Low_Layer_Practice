#!/usr/bin/env bash
# 00-1 の観測実験をまとめて実行する。コンテナ内で実行する:
#   docker compose run --rm lab 00_computer_systems/experiments/00-1/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

echo "== 環境"
uname -m; gcc --version | head -1

echo; echo "== C: 予測 2-1（UB と最適化）"
for cc in gcc clang; do
  for src in overflow overflow_split; do
    for opt in -O0 -O2; do
      "$cc" "$opt" -o "$out/bin" "c/$src.c"
      printf '%-5s %-14s %s: ' "$cc" "$src" "$opt"; "$out/bin"
    done
  done
done
for opt in -O0 -O2; do
  echo "-- gcc $opt の plus_one_is_greater のアセンブリ（AArch64）"
  gcc "$opt" -S -o - c/overflow.c | sed -n '/^plus_one_is_greater:/,/ret/p' | grep -vE '^\s*\.'
done
echo "-- UBSan 付きで実行（-O0）"
for cc in gcc clang; do
  for src in overflow overflow_split; do
    "$cc" -O0 -fsanitize=undefined -o "$out/bin" "c/$src.c"
    printf '%-5s %-14s: ' "$cc" "$src"; "$out/bin" 2>&1 | sed 's|^.*/c/|c/|' | tr '\n' ' '; echo
  done
done

echo; echo "== C: 予測 3-2, 5-3, Q2-2, Q3"
gcc -std=c17 -Wall -Wextra -o "$out/conv_endian" c/conv_endian.c 2>&1 | grep -E 'warning' | sed 's|^.*/c/|c/|' || true
"$out/conv_endian"

echo; echo "== Go: 予測 1, 2-3, 3-1, 4, 5, 6"
(cd go && go run .)

echo; echo "== Rust debug: 予測 2-2, 3-3, 6-3"
(cd rust && cargo run -q 2>&1)
echo; echo "== Rust release"
(cd rust && cargo run -q --release 2>&1)
