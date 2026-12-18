#!/usr/bin/env bash
# docs/signal_basics.md の「観測の実演」。最適化したビルド（サニタイザなし）で測る。
# 実行: docker compose run --rm lab bash projects/p08-minitalk/examples/run_observe.sh
cd /work/projects/p08-minitalk || exit 1
make -s server client >/dev/null || exit 1
mkdir -p build
cc -std=c17 -O2 -o build/client_noack examples/client_noack.c || exit 1

./server > build/out.txt & spid=$!
sleep 0.3
pid=$(head -n 1 build/out.txt)

echo "===== 1. サーバーのシグナルの設定（/proc/$pid/status。16 進のビット: 1 番目が SIGHUP … 10 番目が SIGUSR1、12 番目が SIGUSR2）"
grep -E "SigBlk|SigCgt|SigPnd|ShdPnd" /proc/$pid/status

echo "===== 2. 応答を待たないクライアント（\"hello\" を 5 回ずつ）"
for gap in 0 10 100 1000; do
  for k in 1 2 3 4 5; do
    : > build/before; before=$(wc -c < build/out.txt)
    ./build/client_noack "$pid" "hello" "$gap"; sleep 0.3
    got=$(tail -c +$((before + 1)) build/out.txt | head -c 40 | od -An -c | tr -s ' ' | head -c 60)
    echo "  間隔 ${gap} µs、${k} 回目: [$got]"
  done
done

echo "===== 3. 1 万バイトを送る時間（応答あり）と、1 ビットあたりの往復"
msg=$(head -c 10000 /dev/urandom | base64 -w0 | head -c 10000)
start=$(date +%s%N); ./client "$pid" "$msg"; end=$(date +%s%N)
ms=$(( (end - start) / 1000000 )); bits=$(( (10000 + 1) * 8 ))
echo "  ${ms} ms、${bits} ビット → 1 ビットあたり $(( (end - start) / bits / 1000 )) µs"
echo "===== 4. 同じ 1 万バイトを pipe で送る時間"
start=$(date +%s%N); printf '%s' "$msg" | cat > /dev/null; end=$(date +%s%N)
echo "  $(( (end - start) / 1000 )) µs（cat の起動を含む）"
echo "===== 5. クライアントが呼んだシステムコールの数（\"hello\"、strace -c）"
strace -c -f -e trace=kill,rt_sigsuspend,rt_sigprocmask ./client "$pid" "hello" 2>&1 | grep -E "kill|rt_sig" 
kill $spid
