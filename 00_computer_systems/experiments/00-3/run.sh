#!/usr/bin/env bash
# 00-3 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab 00_computer_systems/experiments/00-3/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

# objdump の出力から、指定した関数だけを切り出す。
fn() { awk -v re="<($1)>:" '$0 ~ re {p=1} p && /^$/ {p=0} p'; }

echo "== 環境"; uname -m; gcc --version | head -1; clang --version | head -1; go version; rustc --version

echo; echo "== C（AArch64, gcc -O1）"
gcc -O1 -g -o "$out/frames" c/frames.c
"$out/frames"
objdump -d --no-show-raw-insn "$out/frames" | fn 'add3|many|callee|caller|make_big'

echo; echo "== C（AArch64, gcc -O0）の caller: 最適化なしのフレーム"
gcc -O0 -c -o "$out/frames0.o" c/frames.c
objdump -d --no-show-raw-insn "$out/frames0.o" | fn caller

echo; echo "== C（x86-64, clang -O1 -S）: 生成して読むだけ"
clang --target=x86_64-linux-gnu -DNO_MAIN -O1 -S -o - c/frames.c \
  | grep -vE '^[[:space:]]*(\.|#)|^\.L' \
  | awk '/^(add3|many|caller|make_big):/ {p=1} p {print} p && /^[ \t]+retq?$/ {p=0; print ""}'

echo; echo "== gdb: fact(1) の時点のバックトレースとフレームの連鎖"
gdb -q -batch \
  -ex 'break fact if n == 1' -ex run -ex bt \
  -ex 'info registers sp x29 x30 pc' \
  -ex 'echo -- x29 が指す [前の x29, 戻り先] を 3 段たどる\n' \
  -ex 'x/2gx $x29' -ex 'x/2gx *(long*)$x29' -ex 'x/2gx **(long**)$x29' \
  -ex 'info symbol *((long*)$x29+1)' \
  "$out/frames" 2>&1 | grep -v '^\[\|^Using\|libthread\|^warning' || true

echo; echo "== Go（arm64, -gcflags=-S）"
(cd go && go build -gcflags=-S -o "$out/gofr" . 2>&1) \
  | awk '/main\.(add3|caller|divmod) STEXT/ {p=1} p && /STEXT/ && !/main\.(add3|caller|divmod) STEXT/ {p=0} p' \
  | grep -vE 'PCDATA|FUNCDATA|^[[:space:]]+0x[0-9a-f]{4} [0-9a-f]{2} ' | sed -E 's/^[[:space:]]+0x[0-9a-f]+ [0-9]+ \(.*\.go:([0-9]+)\)/  L\1/'
"$out/gofr"

echo; echo "== Rust（rustc -O --emit asm）"
rustc --crate-type=lib -O --emit asm -o "$out/frames.s" rust/frames.rs
grep -vE '^\s*\.(cfi|file|loc|p2align|section|globl|type|size|ident)|^\.L(func|tmp)|^\s*//' "$out/frames.s" \
  | awk '/^(add3_c|use_divmod|_R.*divmod):/ {p=1} p {print} p && /^[ \t]+ret$/ {p=0; print ""}'
