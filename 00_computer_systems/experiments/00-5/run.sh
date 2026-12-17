#!/usr/bin/env bash
# 00-5 の観測実験。コンテナ内で実行する:
#   docker compose run --rm lab bash 00_computer_systems/experiments/00-5/run.sh
set -euo pipefail
cd "$(dirname "$0")"
here=$PWD
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
fn() { awk -v re="<($1)>:" '$0 ~ re {p=1} p && /^$/ {p=0} p'; }

echo "== 環境"; gcc --version | head -1; g++ --version | head -1; ld --version | head -1; ldd --version | head -1; go version; rustc --version

echo; echo "== 1. 段階ごとの出力（pipeline/）"
cd pipeline
printf -- '-- プリプロセス後の行数（stdio.h が展開される）: '; gcc -E main.c | wc -l
gcc -O1 -c main.c -o "$out/main.o"; gcc -O1 -c util.c -o "$out/util.o"
echo "-- main.o のセクション（名前・大きさ）"
readelf -SW "$out/main.o" | grep -E '\] \.(text|data|bss|rodata)' | sed -E 's/^ *\[ *[0-9]+\] //' | awk '{print "  " $1, $2, "size=0x" $5}'
echo "-- nm main.o（T=コード D=データ B=bss R=読み取り専用 U=未定義、小文字はローカル）"
nm "$out/main.o"
echo "-- main.o の再配置（リンク時に埋めるアドレス）"
objdump -dr --no-show-raw-insn "$out/main.o" | fn main | grep -E 'R_AARCH64|bl\b'
gcc "$out/main.o" "$out/util.o" -o "$out/prog"
echo "-- リンク後: main の bl の行き先"
objdump -d --no-show-raw-insn "$out/prog" | fn main | grep -E '\bbl\b'
"$out/prog"
echo "-- 実行ファイルの型とセグメント（LOAD の権限）"
file -b "$out/prog" | cut -c1-90
readelf -lW "$out/prog" | grep -E '^ +(INTERP|LOAD|GNU_STACK|GNU_RELRO) ' | awk '{f=$0; sub(/.*0x[0-9a-f]+ 0x[0-9a-f]+ /, "", f); print "  " $1, "flags=" f}'
echo "-- 動的セクション（必要なライブラリと即時バインド）"
readelf -dW "$out/prog" | grep -E 'NEEDED|FLAGS'

echo; echo "== 2. 静的ライブラリの順序"
ar rcs "$out/libutil.a" "$out/util.o"
printf -- '-- gcc -L. -lutil main.o: '
if gcc -L"$out" -lutil "$out/main.o" -o "$out/p1" 2>"$out/err"; then echo "リンク成功"; else grep -m1 -oE "undefined reference to .add." "$out/err"; fi
printf -- '-- gcc main.o -L. -lutil: '
gcc "$out/main.o" -L"$out" -lutil -o "$out/p2" 2>&1 && echo "リンク成功"
echo "-- 同じ関数の定義が 2 つ"
echo 'int add(int a, int b) { return a - b; }' > "$out/util2.c"
gcc -c "$out/util2.c" -o "$out/util2.o"
if gcc "$out/main.o" "$out/util.o" "$out/util2.o" -o "$out/p3" 2>"$out/err"; then echo "リンク成功"; else grep -m1 -oE 'multiple definition of .add.' "$out/err"; fi
cd "$here"

echo; echo "== 3. PLT と遅延バインド"
echo "-- main の printf 呼び出しの行き先"
objdump -d --no-show-raw-insn "$out/prog" | fn main | grep -E 'printf|puts'
echo "-- LD_DEBUG=bindings（ld.so がシンボルを解決した記録）"
LD_DEBUG=bindings "$out/prog" 2>&1 | grep -E "symbol .__printf_chk" | sed -E 's/^ *[0-9]+: *//' | head -2 || true
echo "-- LD_DEBUG=bindings の出力の行数（起動時に解決したシンボルの数）: $(LD_DEBUG=bindings "$out/prog" 2>&1 | grep -c 'binding file')"

echo; echo "== 4. LD_PRELOAD による割り込み"
gcc -O1 -shared -fPIC -o "$out/count_malloc.so" preload/count_malloc.c
echo "-- ls / > /dev/null"; LD_PRELOAD="$out/count_malloc.so" ls / > /dev/null
echo "-- 自作の prog"; LD_PRELOAD="$out/count_malloc.so" "$out/prog" > /dev/null
mkdir -p "$out/gosrc"
cat > "$out/gosrc/hello.go" <<'EOF'
package main

import "fmt"

func main() { fmt.Println("go hello") }
EOF
(cd "$out/gosrc" && go mod init hello >/dev/null 2>&1 && go build -o "$out/gohello" .)
echo "-- Go のバイナリ（cgo なし）"; LD_PRELOAD="$out/count_malloc.so" "$out/gohello"
readelf -dW "$out/gohello" 2>&1 | grep -E 'NEEDED|no dynamic' || echo "  動的セクションなし"
file -b "$out/gohello" | cut -c1-80

echo; echo "== 5. C++: name mangling と vtable（cpp/）"
g++ -std=c++20 -O1 -c cpp/shapes.cpp -o "$out/shapes.o"
echo "-- 定義されたシンボル（mangled → c++filt）"
nm --defined-only "$out/shapes.o" | grep -E ' [TWV] ' | grep -E 'scale|_ZTVN|4Rect4area' | awk '{print $3}' \
  | while read -r s; do printf '  %-32s %s\n' "$s" "$(echo "$s" | c++filt)"; done
echo "-- Rect の vtable（-fdump-lang-class）"
(cd "$out" && g++ -std=c++20 -O1 -fdump-lang-class -c "$here/cpp/shapes.cpp" -o /dev/null)
awk '/^Vtable for geo::Rect/,/^$/' "$out"/*.class
echo "-- total_area の仮想呼び出し"
objdump -d --no-show-raw-insn -C "$out/shapes.o" | fn 'total_area.*' | grep -E 'ldr|blr' | head -4
g++ -std=c++20 -O1 -o "$out/shapes" cpp/shapes.cpp && "$out/shapes"

echo; echo "== 6. Rust の staticlib を C から呼ぶ（ffi/）"
(cd ffi/rustlib && cargo build -q --release --target-dir "$out/rt")
lib="$out/rt/release/librustlib.a"
echo "-- シンボル"
nm --defined-only "$lib" 2>/dev/null | grep -E ' T (rl_|_R.*plain_rust)' | awk '{print "  " $3}'
gcc -O1 ffi/use_rust.c "$lib" -o "$out/use_rust" && "$out/use_rust"
printf -- '-- 実行ファイルの大きさ: '; stat -c %s "$out/use_rust"

echo; echo "== 7. cgo の呼び出しコスト（ffi/cgo/）"
(cd ffi/cgo && go build -o "$out/cgocall" . && "$out/cgocall" && "$out/cgocall")
readelf -dW "$out/cgocall" | grep NEEDED
