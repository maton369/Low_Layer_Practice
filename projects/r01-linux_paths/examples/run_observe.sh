#!/usr/bin/env bash
# r01 の観測。4 つの経路で、カーネルの関数が実際に呼ばれる様子を ftrace（function トレーサー）で見る。
#
# 使い方（リポジトリの根で）:
#   docker compose --profile priv run --rm --user root lab-priv bash /work/projects/r01-linux_paths/examples/run_observe.sh
#
# 読む順番
#   前: docs/linux_paths.md（全体）と、各経路の資料（read.md・epoll.md・fork_cow.md・sched.md）
#   使う: examples/cow_demo.c、examples/epoll_demo.c（この中でビルドする）
#
# 【環境】Docker Desktop の Linux VM（7.0.14-linuxkit、arm64）。資料が読むのは v7.3 のソース。
#   この VM の ftrace は function トレーサーだけ（function_graph が無い）。呼び出しの入れ子は見えず、
#   呼ばれた関数と、それを呼んだ関数（"<-" の右）だけが見える。
#   static で埋め込まれた関数（例: wp_page_copy）は記録できない（available_filter_functions に無い）。
# 安全: 観測のファイル（/var/tmp/r01.dat、1 MiB）のページキャッシュだけを捨てる。
set -u
T=/sys/kernel/tracing
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d /tmp/r01.XXXXXX)
trap 'echo 0 > $T/tracing_on; echo nop > $T/current_tracer; echo > $T/set_ftrace_filter; echo > $T/set_ftrace_pid; rm -rf "$work"' EXIT

[ -e $T/trace ] || mount -t tracefs nodev $T || { echo "tracefs を使えない（lab-priv で動かす）"; exit 1; }
echo "kernel: $(uname -r) $(uname -m)"

# 関数の名前を 1 つずつ足す（記録できない名前が 1 つあると、まとめて書いたときに全部が失敗するため）
set_filter() {
    echo > $T/set_ftrace_filter
    for fn in "$@"; do
        echo "$fn" >> $T/set_ftrace_filter 2>/dev/null || echo "  （記録できない: $fn）"
    done
}
start_trace() { echo function > $T/current_tracer; echo > $T/trace; echo 1 > $T/tracing_on; }
stop_trace() { echo 0 > $T/tracing_on; }
# trace の行から「プロセス名-PID と、関数 <- 呼び出し元」と区切りだけを抜き出す
brief() { grep -v '^#' $T/trace | sed -E 's/^ *([^ ]+) +\[[0-9]+\] [^ ]+ +[0-9.]+: /\1 /'; }

# 観測のプログラムは、Sanitizer なしでビルドする。ASan は影のメモリを大きく確保し、
# そのページフォルトが COW の観測に混ざるため（AGENTS.md §4 の旗の確かめは make check で別に行う）
cc -std=c17 -Wall -Wextra -Wpedantic -Werror -O1 -g -o "$work/cow_demo" "$here/cow_demo.c" || exit 1
cc -std=c17 -Wall -Wextra -Wpedantic -Werror -O1 -g -o "$work/epoll_demo" "$here/epoll_demo.c" || exit 1
cc -std=c17 -Wall -Wextra -Wpedantic -Werror -O1 -g -o "$work/incore" "$here/incore.c" || exit 1

echo
echo "== 1. read: ページキャッシュに外れる・当たる =="
data=/var/tmp/r01.dat
echo "ファイルシステム: $(stat -f -c %T /var/tmp)（コンテナの根。overlayfs の下に ext4）"
dd if=/dev/urandom of=$data bs=64k count=16 status=none
set_filter ksys_read ksys_pread64 vfs_read ovl_read_iter backing_file_read_iter ext4_file_read_iter \
    generic_file_read_iter filemap_read filemap_get_pages filemap_get_read_batch \
    page_cache_sync_ra page_cache_ra_unbounded read_pages ext4_readahead ext4_mpage_readpages
for round in miss hit; do
    # コンテナの中では /proc/sys が読み取り専用で、drop_caches を書けない（【観測】）。そこで、このファイルの
    # キャッシュだけを捨てる: GNU dd の iflag=nocache は、posix_fadvise(POSIX_FADV_DONTNEED) を呼ぶ。
    # DONTNEED は、まだディスクに書いていない（dirty）ページを捨てないので、先に sync で書かせる
    if [ $round = miss ]; then sync "$data"; dd if=$data iflag=nocache count=0 status=none; fi
    echo "-- $round: キャッシュにあるページ / 全部（incore）: $("$work/incore" "$data")"
    start_trace
    # dd は data の先頭 4096 バイトを 1 回 read する（動的リンカーも ELF の見出しを読むので、その分も記録される）。
    # PID では絞らず、記録した行をプロセス名 dd で選ぶ（【観測】set_ftrace_pid を先に書いてから記録を始めると、
    # 何も記録されなかった。理由は未確認）
    dd if=$data of=/dev/null bs=4096 count=1 status=none
    stop_trace
    echo "   呼ばれた回数 関数"
    brief | grep '^dd-' | awk '{print $2}' | sort | uniq -c | sort -k2
done

echo
echo "== 2. epoll_wait: パイプへの書き込みで起こされる =="
set_filter do_epoll_wait ep_ptable_queue_proc ep_poll_callback ep_send_events schedule_hrtimeout_range pipe_write
start_trace
"$work/epoll_demo"
stop_trace
brief | grep -E 'epoll_demo|tracing_mark' | grep -vE 'sh-|dd-' | head -40

echo
echo "== 3. fork と COW: 物理ページの番号（PFN）と do_wp_page =="
set_filter kernel_clone copy_process dup_mmap copy_page_range wake_up_new_task do_wp_page
start_trace
"$work/cow_demo"
stop_trace
echo "-- ftrace（cow_demo の行と区切り。do_wp_page は区切りの間の回数を見る）"
brief | grep -E 'cow_demo|tracing_mark' | awk '
    /tracing_mark_write/ { if (n) printf "    （do_wp_page %d 回）\n", n; n = 0; sub(/.*tracing_mark_write: /, ""); print "  [" $0 "]"; next }
    /do_wp_page/ { n++; next }
    { print "  " $0 }
    END { if (n) printf "    （do_wp_page %d 回）\n", n }'

echo
echo "== 4. スケジューラ: 1 つの CPU で nice 0 と nice 5 を 3 秒回す =="
# 2 つの回し続けるプロセスを、CPU 0 だけで動かす。EEVDF は、重み（nice 0 = 1024、nice 5 = 335）の比で
# 仮想時間を進めるので、CPU の時間の比は 1024 : 335（約 75% : 25%）になると予想する
taskset -c 0 sh -c 'while :; do :; done' & p0=$!
taskset -c 0 nice -n 5 sh -c 'while :; do :; done' & p5=$!
sleep 3
ticks() { awk '{print $14 + $15}' /proc/$1/stat; }  # utime + stime（単位は clock tick）
t0=$(ticks $p0); t5=$(ticks $p5)
kill $p0 $p5; wait $p0 $p5 2>/dev/null
awk -v a="$t0" -v b="$t5" 'BEGIN {
    printf "nice 0: %d tick, nice 5: %d tick → %.1f%% : %.1f%%（予想 %.1f%% : %.1f%%）\n",
        a, b, 100*a/(a+b), 100*b/(a+b), 100*1024/1359, 100*335/1359 }'
