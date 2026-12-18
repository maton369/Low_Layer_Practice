#!/usr/bin/env bash
# docs/debug_tools.md の実演を全部実行する。
# 実行: docker compose run --rm lab bash projects/p43-debug_tools/run_investigations.sh
cd /work/projects/p43-debug_tools || exit 1
B=build; mkdir -p $B
ASAN="-std=c17 -g -O0 -fsanitize=address -fno-omit-frame-pointer"
PLAIN="-std=c17 -g -O0"
export ASAN_OPTIONS=color=never

echo "########## 1. 確保の 1 バイト不足（ASan）"
cc $ASAN -o $B/b1 bugs/b1_off_by_one.c && ./$B/b1 2>&1 | grep -E "ERROR|WRITE|READ|#[0-9] .* in (join|main|strcat|__interceptor)|located|allocated by|SUMMARY" | head -12
cc $ASAN -DFIXED -o $B/b1f bugs/b1_off_by_one.c && echo "--- FIXED:" && ./$B/b1f

echo "########## 2. 解放後の使用（ASan）"
cc $ASAN -o $B/b2 bugs/b2_use_after_free.c && ./$B/b2 2>&1 | grep -E "ERROR|READ|#[0-9] .* in (free_all|main|push|malloc|free)|freed by|previously allocated|SUMMARY" | head -14
cc $ASAN -DFIXED -o $B/b2f bugs/b2_use_after_free.c && echo "--- FIXED:" && ./$B/b2f

echo "########## 3. NULL の先を読んで落ちる（コアダンプと gdb）"
cc $PLAIN -o $B/b3 bugs/b3_crash.c
( cd $B && rm -f core* && ulimit -c unlimited && ./b3; echo "終了コード $?（128 + 11 = SIGSEGV）"; ls core* )
gdb -q -batch -x bugs/b3.gdb $B/b3 $B/core 2>&1 | grep -v "^\[New\|libthread_db\|warning"
cc $PLAIN -DFIXED -o $B/b3f bugs/b3_crash.c && echo "--- FIXED:" && ./$B/b3f

echo "########## 4. 構造体の中のはみ出し（ASan は見つけない → gdb の watchpoint）"
cc $ASAN -o $B/b4a bugs/b4_stray_write.c && echo "--- ASan 付き:" && ./$B/b4a; echo "終了コード $?"
cc $PLAIN -o $B/b4 bugs/b4_stray_write.c
gdb -q -batch -x bugs/b4.gdb $B/b4 2>&1 | grep -E "Old value|New value|^[0-9]+\s|watchpoint 2" | head -24
cc $PLAIN -DFIXED -o $B/b4f bugs/b4_stray_write.c && echo "--- FIXED:" && ./$B/b4f

echo "########## 5. fd の閉じ忘れ（/proc と lsof）"
cc $PLAIN -o $B/b5 bugs/b5_fd_leak.c
( ulimit -n 32; ./$B/b5 & pid=$!; sleep 1
  echo "--- /proc/$pid/fd の数: $(ls /proc/$pid/fd | wc -l)"
  echo "--- /proc/$pid/fd の中身（先頭 6 つ）"; ls -l /proc/$pid/fd | awk '{print $9, $10, $11}' | head -7
  echo "--- lsof（最後の 3 行）"; lsof -p $pid 2>/dev/null | tail -3
  echo "--- 上限"; grep "open files" /proc/$pid/limits
  wait $pid )
cc $PLAIN -DFIXED -o $B/b5f bugs/b5_fd_leak.c && echo "--- FIXED:" && ( ulimit -n 32; ./$B/b5f )

echo "########## 6. 止まったまま終わらない（/proc、strace、gdb）"
cc $PLAIN -o $B/b6 bugs/b6_hang.c
./$B/b6 > $B/b6.out & pid=$!; sleep 1
echo "--- 状態: $(awk '{print $3}' /proc/$pid/stat)（S = 何かを待って眠っている）  wchan: $(cat /proc/$pid/wchan)"
echo "--- /proc/$pid/fd"; ls -l /proc/$pid/fd | awk 'NR>1 {print $9, $10, $11}'
echo "--- strace -p（2 秒だけ付く）"; timeout 2 strace -p $pid 2>&1 | head -3
echo "--- gdb -p"; gdb -q -batch -p $pid -x bugs/b6.gdb 2>&1 | grep -E "^#|frame at" | head -6
kill $pid 2>/dev/null; wait $pid 2>/dev/null
cc $PLAIN -DFIXED -o $B/b6f bugs/b6_hang.c && echo "--- FIXED:" && timeout 5 ./$B/b6f; echo "終了コード $?"
