#!/usr/bin/env bash
# docs/build_link.md の実演を全部実行する。作業は build/ の中で行う。
# 実行: docker compose run --rm lab bash projects/p45-build_link/demo/run_demo.sh
P=/work/projects/p45-build_link; L=/work/projects/p01-libft
B=$P/build; rm -rf $B; mkdir -p $B; cd $B || exit 1
CF="-std=c17 -Wall -Wextra -O1 -I$L/include"

echo "########## 1. 4 つの段階（前処理・コンパイル・アセンブル・リンク）"
cc $CF -E $P/demo/main.c -o main.i
cc $CF -S $P/demo/main.c -o main.s
cc $CF -c $P/demo/main.c -o main.o
for f in main.i main.s main.o; do printf '%-8s %6s バイト  %s\n' $f $(stat -c %s $f) "$(file -b $f | cut -c1-60)"; done
echo "--- main.i の最後の 4 行（#include が展開され、ヘッダの宣言が並ぶ）"; tail -4 main.i
echo "--- main.s の main（アセンブリ）"; sed -n '/^main:/,/ret/p' main.s | head -12

echo "########## 2. オブジェクトファイルのシンボル（nm）"
for f in $L/src/*.c; do cc $CF -c $f -o $(basename ${f%.c}).o; done
echo "--- main.o"; nm main.o
echo "--- str.o（一部）"; nm str.o | grep -E " (T|U) " | head -8
echo "--- mem.o"; nm mem.o

echo "########## 3. 静的ライブラリ（ar）と、必要な部分だけ取り込むリンク"
ar rcs libft.a ctype.o mem.o str.o conv.o gen.o put.o list.o
ar t libft.a | tr '\n' ' '; echo
cc main.o -L. -lft -o main_static
echo "--- main_static に入った ft_ の関数"; nm main_static | grep " T ft_" | awk '{print $3}' | tr '\n' ' '; echo
./main_static hello; echo "終了コード $?（\"hello\" の長さ）"

echo "########## 4. リンクのエラーを再現する"
echo "--- (a) ライブラリを渡し忘れる"; cc main.o -o x 2>&1 | grep -E "undefined|error" | head -2
echo "--- (b) ライブラリを main.o より先に書く"; cc -L. -lft main.o -o x 2>&1 | grep -E "undefined|error" | head -2
echo "--- (c) 同じ関数の定義が 2 つ"; cc $CF -c $P/demo/dup.c -o dup.o; cc main.o dup.o str.o mem.o -o x 2>&1 | grep -E "multiple|first defined|error" | head -3

echo "########## 5. 共有ライブラリ（動的リンク）"
for f in $L/src/*.c; do cc $CF -fPIC -c $f -o pic_$(basename ${f%.c}).o; done
cc -shared -Wl,-soname,libft.so.1 -o libft.so.1.0 pic_*.o
ln -sf libft.so.1.0 libft.so.1; ln -sf libft.so.1 libft.so
cc main.o -L. -lft -o main_dynamic
printf '%-14s %6s バイト\n' main_static $(stat -c %s main_static) main_dynamic $(stat -c %s main_dynamic)
echo "--- main_dynamic の NEEDED（実行時に要るライブラリ）"; readelf -d main_dynamic | grep NEEDED
echo "--- libft.so.1.0 の SONAME"; readelf -d libft.so.1.0 | grep SONAME
echo "--- そのまま動かす"; ./main_dynamic hello; echo "終了コード $?"
echo "--- LD_LIBRARY_PATH を付けて動かす"; LD_LIBRARY_PATH=. ./main_dynamic hello; echo "終了コード $?"
echo "--- ldd"; LD_LIBRARY_PATH=. ldd main_dynamic
echo "--- LD_DEBUG=libs（ローダがライブラリを探す様子。一部）"; LD_LIBRARY_PATH=. LD_DEBUG=libs ./main_dynamic hello 2>&1 | grep -E "find library|trying file|calling init" | head -6
echo "--- LD_DEBUG=bindings（ft_strlen がどこに結び付いたか）"; LD_LIBRARY_PATH=. LD_DEBUG=bindings ./main_dynamic hello 2>&1 | grep ft_strlen
echo "--- RUNPATH を埋め込む（\$ORIGIN = 実行ファイルのある場所）"
cc main.o -L. -lft -Wl,-rpath,'$ORIGIN' -o main_runpath
readelf -d main_runpath | grep -E "RUNPATH|RPATH"
./main_runpath hello; echo "LD_LIBRARY_PATH なしで終了コード $?"
LD_DEBUG=libs ./main_runpath hello 2>&1 | grep -E "find library=libft|search path=|trying file=.*libft" | head -3
echo "--- main_dynamic の中の呼び出し（PLT 経由）"; objdump -d main_dynamic | grep -A0 -E "bl\s.*ft_strlen" | head -2

echo "########## 6. Make: 変わったファイルだけ作り直す（p01 の Makefile。.c ごとの規則と -MMD）"
cd $L && make -s clean
echo "--- 1 回目"; make 2>&1 | grep -oE "src/[a-z]+\.c" | tr '\n' ' '; echo
echo "--- mem.c だけを変えた後"; touch src/mem.c; make 2>&1 | grep -oE "src/[a-z]+\.c|ar rcs" | tr '\n' ' '; echo
echo "--- 何も変えずにもう一度"; make 2>&1 | head -1
echo "--- ヘッダ libft.h を変えた後"; touch include/libft.h; make 2>&1 | grep -oE "src/[a-z]+\.c" | tr '\n' ' '; echo
echo "--- build/mem.d（-MMD が書いた依存の一覧）"; cat build/mem.d
make -s clean
