#!/usr/bin/env bash
# テストの pcap を記録し直す（記録したものはリポジトリに入れてある。普段は動かさなくてよい）。
# 実行: docker compose --profile priv run --rm --user root lab-priv bash projects/p13-packet_parser/tests/make_pcaps.sh
# 新しいネットワークの名前空間（unshare -n）の中で、lo と veth の上のやり取りを tcpdump で記録する。
[ "${INNER:-}" = 1 ] || exec env INNER=1 unshare -n bash "$0"
cd "$(dirname "$0")/pcaps" || exit 1
ip link set lo up
# 記録: $1 = ファイル名、$2 = インターフェース、$3 = フィルター、$4 = 動かす命令
capture() {
  tcpdump -i "$2" -w "$1" -U "$3" 2>/dev/null & local dump=$!
  sleep 1; eval "$4"; sleep 1
  kill $dump; wait $dump 2>/dev/null
  echo "$1: $(tcpdump -r "$1" 2>/dev/null | wc -l) パケット"
}

# TCP（IPv4・IPv6）: つないで、双方向に少し送り、両方が閉じる
tcp_talk() {
  python3 - "$1" <<'PY'
import socket, sys, threading
host = sys.argv[1]
fam = socket.AF_INET6 if ":" in host else socket.AF_INET
srv = socket.socket(fam); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)  # 前の接続の TIME_WAIT があっても使う
srv.bind((host, 9000)); srv.listen(1)
def serve():
    c, _ = srv.accept()
    data = c.recv(100); c.sendall(b"pong:" + data); c.close()
t = threading.Thread(target=serve); t.start()
cl = socket.socket(fam); cl.connect((host, 9000)); cl.sendall(b"ping"); cl.recv(100); cl.close(); t.join()
PY
}
capture tcp4.pcap lo 'tcp port 9000' "tcp_talk 127.0.0.1"
capture tcp6.pcap lo 'tcp port 9000' "tcp_talk ::1"

# UDP と DNS: 127.0.0.1:53 に小さな DNS サーバーを置き、dig で問い合わせる
python3 - <<'PY' &
import socket, struct
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 53))
for _ in range(4):
    q, addr = s.recvfrom(512)
    qid, flags = struct.unpack("!HH", q[:4])
    end = q.index(b"\0", 12) + 5           # 質問の名前の終わり + QTYPE + QCLASS
    question = q[12:end]
    qtype = struct.unpack("!H", q[end - 4:end - 2])[0]
    name = q[12:end - 4]
    if b"nope" in name:                    # ない名前 → NXDomain
        s.sendto(struct.pack("!HHHHHH", qid, 0x8183, 1, 0, 0, 0) + question, addr); continue
    answers = b""
    if qtype == 1:                         # A: CNAME と A を返す（名前の圧縮: 0xc00c = 質問の名前）
        cname = b"\x03www\x07example\x04test\x00"
        answers += b"\xc0\x0c" + struct.pack("!HHIH", 5, 1, 300, len(cname)) + cname
        answers += b"\xc0\x0c" + struct.pack("!HHIH", 1, 1, 300, 4) + bytes([192, 0, 2, 7])
        n = 2
    else:                                  # AAAA
        answers += b"\xc0\x0c" + struct.pack("!HHIH", 28, 1, 300, 16) + bytes.fromhex("20010db8000000000000000000000007")
        n = 1
    s.sendto(struct.pack("!HHHHHH", qid, 0x8580, 1, n, 0, 0) + question + answers, addr)
PY
sleep 0.5
capture dns.pcap lo 'udp port 53' "dig +short +tries=1 +time=1 @127.0.0.1 a.example.test A; dig +short +tries=1 +time=1 @127.0.0.1 a.example.test AAAA; dig +short +norecurse +tries=1 +time=1 @127.0.0.1 nope.example.test A; dig +short +tries=1 +time=1 @127.0.0.1 b.example.test A"
wait

# ICMP: ping 2 回
capture icmp.pcap lo 'icmp' "ping -c 2 -i 0.2 127.0.0.1 > /dev/null"

# ARP: veth の両端を別の名前空間に置き、問い合わせと返事を起こす
ip netns add peer
ip link add v0 type veth peer name v1 netns peer
ip addr add 10.7.0.1/24 dev v0 && ip link set v0 up
ip netns exec peer ip addr add 10.7.0.2/24 dev v1 && ip netns exec peer ip link set v1 up
sleep 1
capture arp.pcap v0 'arp or icmp' "ping -c 1 10.7.0.2 > /dev/null"
ip netns del peer

# 切り詰め: 先頭の 60 バイトだけを記録（-s 60）した TCP
tcpdump -i lo -s 60 -w trunc.pcap -U 'tcp port 9000' 2>/dev/null & dump=$!
sleep 1; tcp_talk 127.0.0.1; sleep 1; kill $dump; wait $dump 2>/dev/null
echo "trunc.pcap: $(tcpdump -r trunc.pcap 2>/dev/null | wc -l) パケット"
ls -l
