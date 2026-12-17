#!/usr/bin/env bash
# プールとアリーナをビルドしてテストする。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/exercises/01-7-pool/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer"
for cc in gcc clang; do
  printf -- '-- %s: ' "$cc"
  "$cc" $flags -O1 -o "$out/t" test_alloc.c alloc.c
  ASAN_OPTIONS=allocator_may_return_null=1 "$out/t"
done
echo "== 解放後の使用（ASan の毒で検出されるはず）"
gcc $flags -O1 -o "$out/uaf" uaf.c alloc.c
if "$out/uaf" >"$out/log" 2>&1; then echo "検出できなかった"; cat "$out/log"; else grep -m3 -E 'ERROR|WRITE|#1 ' "$out/log"; fi
