#!/usr/bin/env bash
# vec をビルドしてテストする。コンテナ内で実行する:
#   docker compose run --rm lab bash 01_data_structures_and_memory/exercises/01-1-vec/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -g -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer"
for cc in gcc clang; do
  printf -- '-- %s: ' "$cc"
  # ASan は巨大な確保の失敗を既定ではエラーとして止めるので、NULL を返すようにする（テストで確かめるため）。
  "$cc" $flags -O1 -o "$out/t" test_vec.c vec.c
  ASAN_OPTIONS=allocator_may_return_null=1 "$out/t"
done
