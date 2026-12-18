#!/usr/bin/env bash
# docs/kv_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p30-kv_log/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
cargo build --quiet --release || exit 1
bin=target/release/kvlog
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "===== 1. fdatasync の有無で、put の速さ（100 バイトの値、3 回）"
for i in 1 2 3; do
  "$bin" "$work/s$i" bench 3000 | sed 's/^/sync:    /'
  "$bin" "$work/n$i" bench 300000 --no-sync | sed 's/^/no-sync: /'
done

echo "===== 2. 1 回の put のシステムコール（strace）"
strace -f -e trace=write,fdatasync,fsync,openat,rename,unlink,ftruncate -o "$work/t" "$bin" "$work/st" put key value > /dev/null
grep -v -E "ld.so|/etc/|/lib|/proc|/sys" "$work/t" | grep -E "write\(3|fdatasync|fsync|openat.*log|openat\(AT_FDCWD, \"$work/st\"" | sed "s|$work|…|g" | cut -c1-120

echo "===== 3. write が返っても、データはまだメモリ（ページキャッシュ）にある: /proc/meminfo の Dirty"
grep -E "^Dirty|^Writeback:" /proc/meminfo
"$bin" "$work/dirty" bench 200000 --no-sync > /dev/null
echo "--- 200000 回 put（約 23 MB、fsync なし）の直後"
grep -E "^Dirty|^Writeback:" /proc/meminfo
sync
echo "--- sync（全部をディスクへ書かせて待つ）の後"
grep -E "^Dirty|^Writeback:" /proc/meminfo
echo "（書き戻しの決まり: dirty_expire_centisecs $(cat /proc/sys/vm/dirty_expire_centisecs) = この時間より古い汚れたページを書き戻す、dirty_writeback_centisecs $(cat /proc/sys/vm/dirty_writeback_centisecs)）"

echo "===== 4. kill -9 は、1 回の write を途中で切るか"
echo "--- kvlog（1 レコード約 230 バイト）を 20 回 kill -9: 途中で切れたレコードの数"
torn=0
for i in $(seq 1 20); do
  d="$work/kill-$i"
  "$bin" "$d" load 1000000 --no-sync > /dev/null & pid=$!
  sleep "0.$((RANDOM % 4 + 1))"; kill -9 $pid; wait $pid 2>/dev/null
  t=$("$bin" "$d" stats | awk '{print $NF}'); [ "$t" -gt 0 ] && torn=$((torn + 1))
done
echo "20 回のうち $torn 回"
echo "--- 128 MiB を 1 回の write で書く途中で kill -9（5 回）: ファイルに残った大きさ"
for i in 1 2 3 4 5; do
  f="$work/big-$i"
  python3 -c "
import os, sys
fd = os.open(sys.argv[1], os.O_WRONLY | os.O_CREAT | os.O_TRUNC)
buf = b'x' * (128 << 20)
print('ready', flush=True)
os.write(fd, buf)
" "$f" > "$work/ready" & pid=$!
  until grep -q ready "$work/ready" 2>/dev/null; do :; done
  sleep "0.0$((RANDOM % 5 + 1))"; kill -9 $pid; wait $pid 2>/dev/null
  echo "回 $i: $(stat -c %s "$f") バイト（全部なら $((128 << 20))）"
done

echo "===== 5. 圧縮の前後"
d="$work/compact"
"$bin" "$d" bench 20000 --no-sync > /dev/null   # k0..k19999 を 1 回ずつ
"$bin" "$d" bench 20000 --no-sync > /dev/null   # 同じキーを、もう 1 回（前の 20000 個は死んだ値）
"$bin" "$d" stats
"$bin" "$d" compact
"$bin" "$d" stats
ls "$d"
