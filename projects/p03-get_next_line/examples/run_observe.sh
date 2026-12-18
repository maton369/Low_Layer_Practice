#!/usr/bin/env bash
# docs/read_basics.md の「観測の実演」を実行する。
# 実行: docker compose run --rm lab bash projects/p03-get_next_line/examples/run_observe.sh
cd /work/projects/p03-get_next_line || exit 1
mkdir -p build
printf 'ab\ncde' > build/abcde.txt
cc -std=c17 -Wall -Wextra -g -O1 -fsanitize=address -D BUFFER_SIZE=4 -Iinclude -I../p01-libft/include \
  -o build/gnl_trace examples/gnl_trace.c src/*.c ../p01-libft/src/*.c || exit 1
echo "===== 1. BUFFER_SIZE = 4 で \"ab\\ncde\" を最後まで読む（3 番の fd の read だけ表示）"
strace -e trace=read -e read=none -o build/gnl.trace ./build/gnl_trace build/abcde.txt
grep 'read(3' build/gnl.trace | tail -4   # それより前の fd 3 の read は、ASan が起動時に自分用のファイルを読んだもの
echo "===== 2. 1 行だけ読んでやめる（持ち越し \"c\" が残る）。LeakSanitizer は報告するか"
ASAN_OPTIONS=detect_leaks=1 ./build/gnl_trace build/abcde.txt stop; echo "終了コード $?"
echo "===== 3. 同じく、LeakSanitizer に「まだたどれる箱」も報告させる"
ASAN_OPTIONS=detect_leaks=1 LSAN_OPTIONS=report_objects=1:use_globals=0 ./build/gnl_trace build/abcde.txt stop > build/lsan.log 2>&1; echo "終了コード $?"
grep -E 'leak of|#1 .* in (state_get|state_reserve|take_line|get_next_line) ' build/lsan.log
grep SUMMARY build/lsan.log
