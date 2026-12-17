#!/usr/bin/env bash
# 00-5 Investigate: 共有ライブラリを 1.0 → 1.1 に更新したら、再ビルドしていないアプリの出力がおかしくなった。
#   docker compose run --rm lab bash 00_computer_systems/experiments/00-5/investigate/run.sh
set -uo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/lib"
run() { "$@" 2>&1; echo "  (exit=$?)"; }
# soname（libshape.so.1）は、アプリが実行時に探すライブラリの名前。1.0 と 1.1 で同じにした。
build_lib() { gcc -g -O1 -shared -fPIC -Wl,-soname,libshape.so.1 -I"$1" -o "$out/lib/libshape.so.1" "$1/shape.c"; }

echo "== 1. 1.0 のライブラリでアプリをビルドして実行"
build_lib v1
ln -sf libshape.so.1 "$out/lib/libshape.so"
gcc -g -O1 -Iv1 -o "$out/app" app.c -L"$out/lib" -lshape
run env LD_LIBRARY_PATH="$out/lib" "$out/app"

echo; echo "== 2. ライブラリだけを 1.1 に置き換える（アプリは再ビルドしない）"
build_lib v2
run env LD_LIBRARY_PATH="$out/lib" "$out/app"

echo "-- スタックプロテクタなしでビルドしたアプリの場合"
gcc -g -O1 -fno-stack-protector -Iv1 -o "$out/app_nossp" app.c -L"$out/lib" -lshape
run env LD_LIBRARY_PATH="$out/lib" "$out/app_nossp"

echo; echo "== 3. 調査: リンクと読み込みは成功しているか"
readelf -dW "$out/app" | grep -E 'NEEDED.*shape'
readelf -dW "$out/lib/libshape.so.1" | grep SONAME
LD_LIBRARY_PATH="$out/lib" ldd "$out/app" | grep shape
echo "-- 関数の名前（シンボル）は 1.0 と 1.1 で同じ"
nm -D --defined-only "$out/lib/libshape.so.1" | grep shape_

echo; echo "== 4. 調査: デバッグ情報で構造体の配置を比べる"
echo "-- アプリが知っている struct shape"
gdb -q -batch -ex 'ptype /o struct shape' "$out/app" 2>&1 | grep -vE '^$'
echo "-- ライブラリ 1.1 が使う struct shape"
gdb -q -batch -ex 'ptype /o struct shape' "$out/lib/libshape.so.1" 2>&1 | grep -vE '^$'

echo; echo "== 5. 調査: AddressSanitizer 付きでアプリをビルドし直して 1.1 で実行"
gcc -g -O1 -fsanitize=address -fno-omit-frame-pointer -Iv1 -o "$out/app_asan" app.c -L"$out/lib" -lshape
run env LD_LIBRARY_PATH="$out/lib" "$out/app_asan"

echo; echo "== 6. 修正 A: 互換性を壊したので soname を上げる（libshape.so.2）"
gcc -g -O1 -shared -fPIC -Wl,-soname,libshape.so.2 -Iv2 -o "$out/lib/libshape.so.2" v2/shape.c
build_lib v1  # 1.0 を libshape.so.1 として残す
run env LD_LIBRARY_PATH="$out/lib" "$out/app"
echo "-- 1.0 を削除した場合"
rm "$out/lib/libshape.so.1"
run env LD_LIBRARY_PATH="$out/lib" "$out/app"

echo; echo "== 7. 修正 B: 不透明型（構造体の中身を公開しない）"
gcc -g -O1 -shared -fPIC -Wl,-soname,libshape.so.1 -Iopaque -o "$out/lib/libshape.so.1" opaque/shape_v1.c
gcc -g -O1 -Iopaque -o "$out/app_opaque" opaque/app.c -L"$out/lib" -l:libshape.so.1
echo "-- 1.0"; run env LD_LIBRARY_PATH="$out/lib" "$out/app_opaque"
gcc -g -O1 -shared -fPIC -Wl,-soname,libshape.so.1 -Iopaque -o "$out/lib/libshape.so.1" opaque/shape_v2.c
echo "-- 1.1 に置き換え（アプリは再ビルドしない）"; run env LD_LIBRARY_PATH="$out/lib" "$out/app_opaque"
