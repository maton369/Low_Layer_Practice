#!/usr/bin/env bash
# docs/ping_basics.md の観測。root が要る。
# 実行: docker compose --profile priv run --rm --user root lab-priv bash projects/p16-ping/examples/run_observe.sh
[ "${INNER:-}" = 1 ] || exec env INNER=1 unshare -n -m bash "$0"
cd "$(dirname "$0")/.." || exit 1
mount -o remount,rw /proc/sys
make -s ft_ping || exit 1
work=$(mktemp -d)
trap 'ip netns del r 2>/dev/null; rm -rf "$work"' EXIT
ip link set lo up
ip netns add r
ip link add v0 type veth peer name v1 netns r
ip addr add 10.1.0.2/24 dev v0 && ip link set v0 up && ip route add default via 10.1.0.1
ip netns exec r sh -c 'ip link set lo up; ip addr add 10.1.0.1/24 dev v1; ip link set v1 up; ip route add unreachable 10.9.0.0/16'
sleep 1

echo "===== 1. raw と ping ソケット: システムコール（ft_ping -c 1 -t 1 10.9.0.1。TTL 1 なので、ルーターが TTL 切れを返す）"
for kind in raw dgram; do
  sysctl -qw net.ipv4.ping_group_range="$([ $kind = dgram ] && echo '0 2147483647' || echo '1 0')"
  echo "--- -k $kind"
  strace -e trace=socket,setsockopt,sendto,recvmsg,poll -o "$work/trace" ./ft_ping -k $kind -c 1 -t 1 -W 1 10.9.0.1 > /dev/null
  grep -v -E "EAGAIN|resumed|unfinished|^\+\+\+" "$work/trace" | grep -E "socket\(AF_INET|setsockopt|sendto|recvmsg|poll" \
    | sed -E 's/"[^"]*"(\.\.\.)?, 64, 0/…, 64, 0/; s/, msg_namelen=.*\}, (MSG_[A-Z_|]+|0)\) = /, …}, \1) = /'
done

echo "===== 2. id は誰が入れるか（tcpdump で、送った要求の id を見る。ft_ping は id に自分の pid を入れる）"
for kind in raw dgram; do
  sysctl -qw net.ipv4.ping_group_range="$([ $kind = dgram ] && echo '0 2147483647' || echo '1 0')"
  tcpdump -i lo -nn -l 'icmp[icmptype] == icmp-echo' > "$work/dump" 2>/dev/null & d=$!
  sleep 0.5
  ./ft_ping -k $kind -c 1 127.0.0.1 > /dev/null & p=$!
  wait $p; sleep 0.5; kill $d; wait $d 2>/dev/null
  echo "-k $kind: ft_ping の pid $p → 要求の $(grep -o 'id [0-9]*' "$work/dump" | head -1)"
done

echo "===== 3. ルーターは ICMP の誤りを間引く（unreachable の経路へ 0.05 秒おきに 20 回）"
sysctl -qw net.ipv4.ping_group_range="1 0"
./ft_ping -k raw -c 20 -i 0.05 -W 1 10.9.0.1 > "$work/out"
grep -o "icmp_seq=[0-9]*" "$work/out" | tr '\n' ' '; echo
tail -2 "$work/out" | head -1
echo "（ルーターの名前空間の net.ipv4.route: $(ip netns exec r ls /proc/sys/net/ipv4/route | tr '\n' ' ')）"
echo "（この名前空間（init_net ではない）の外: $(ls /proc/sys/net/ipv4/route 2>/dev/null | grep -E 'error' | tr '\n' ' ')）"
