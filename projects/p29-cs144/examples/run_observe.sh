#!/usr/bin/env bash
# docs/tcp_basics.md の観測（Linux 側。CS144 の解答は含まない）。
# 実行: docker compose --profile priv run --rm --user root lab-priv bash projects/p29-cs144/examples/run_observe.sh
# 全体を新しいネットワークの名前空間（unshare -n）で動かし、コンテナのネットワークを変えない。
[ "${INNER:-}" = 1 ] || exec env INNER=1 unshare -n bash "$0"
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
cc -std=c17 -O2 -Wall -Wextra tcp_pair.c -o "$out/tcp_pair" || exit 1
ip link set lo up

echo "===== 1. 3 回の握手・データ・FIN の番号（lo、-S で絶対の番号）"
tcpdump -i lo -n -S -l 'tcp port 9000' > "$out/pair.txt" 2>/dev/null & dump=$!
sleep 1; "$out/tcp_pair"; sleep 1; kill $dump; wait $dump 2>/dev/null
sed -E 's/^[0-9:.]+ IP //; s/, options \[.*\]//' "$out/pair.txt"
echo "--- SYN の options（wscale = 窓の倍率。上の win は、ヘッダの欄の生の値で、実際の窓 = win × 2^wscale）"
grep -o 'Flags \[S\.\?\].*wscale [0-9]*' "$out/pair.txt" | sed -E 's/, seq.*options \[/ … [/' 

echo "===== 2. 窓が 0 になると、送る側は窓の探りを送る（3 秒）"
tcpdump -i lo -n -S -l 'tcp port 9000' > "$out/zero.txt" 2>/dev/null & dump=$!
sleep 1; "$out/tcp_pair" zero; sleep 1; kill $dump; wait $dump 2>/dev/null
echo "win 0 を含む行: $(grep -c 'win 0,' "$out/zero.txt")"
grep -m1 -B1 'win 0,' "$out/zero.txt" | sed -E 's/, options \[.*\]//'
echo "--- 窓が 0 の後、9000 番へ送られた長さ 0 か 1 の断片（窓の探り）の時刻"
awk '/win 0,/ {z = 1} z && /> 127.0.0.1.9000/ && /length [01]$/ {print $1}' "$out/zero.txt" | head -6

echo "===== 3. 返事の来ない相手への SYN の送り直しの間隔（dummy は送ったものを捨てる。12 秒）"
sysctl net.ipv4.tcp_syn_retries net.ipv4.tcp_syn_linear_timeouts 2>&1
ip link add d0 type dummy && ip addr add 10.9.9.1/24 dev d0 && ip link set d0 up
tcpdump -i d0 -n -tt -l 'tcp[tcpflags] & tcp-syn != 0' > "$out/syn.txt" 2>/dev/null & dump=$!
sleep 1; timeout 12 bash -c 'exec 3<>/dev/tcp/10.9.9.2/80' 2>/dev/null; kill $dump; wait $dump 2>/dev/null
awk '/Flags \[S\]/ {n++; t = $1; if (n > 1) printf "SYN %d: 前から %.1f 秒\n", n, t - prev; else print "SYN 1"; prev = t}' "$out/syn.txt"

echo "===== 4. 最長一致の経路（ip route get）"
ip route add 10.0.0.0/8 dev d0
ip route add 10.9.0.0/16 via 10.9.9.254 dev d0
for dst in 10.1.2.3 10.9.1.1 10.9.9.7 192.0.2.1; do echo "$dst → $(ip route get $dst 2>&1 | head -1)"; done

echo "===== 5. ARP（veth の両端を別の名前空間に置く）"
ip netns add peer
ip link add v0 type veth peer name v1 netns peer
ip addr add 10.7.0.1/24 dev v0 && ip link set v0 up
ip netns exec peer ip addr add 10.7.0.2/24 dev v1 && ip netns exec peer ip link set v1 up && ip netns exec peer ip link set lo up
sleep 1
tcpdump -i v0 -n -e -l arp > "$out/arp.txt" 2>/dev/null & dump=$!
sleep 1; timeout 2 bash -c 'exec 3<>/dev/tcp/10.7.0.2/80' 2>/dev/null; sleep 1; kill $dump; wait $dump 2>/dev/null
sed -E 's/^[0-9:.]+ //' "$out/arp.txt"
echo "--- こちらの表: $(ip neigh show dev v0)"
echo "--- 相手の表（問い合わせから覚えた）: $(ip netns exec peer ip neigh show dev v1)"
echo "--- 覚えた対応を確かめ直すまでの基準の時間: $(cat /proc/sys/net/ipv4/neigh/v0/base_reachable_time_ms 2>&1) ms"
ip netns del peer
rm -rf "$out"
