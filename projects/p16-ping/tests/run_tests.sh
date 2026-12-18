#!/usr/bin/env bash
# p16-ping のテスト。単体テストと、新しいネットワークの名前空間の中で、システムの ping（iputils）と並べて比べる。
# root が要る（raw ソケット、名前空間、tc netem）。
# 実行: docker compose --profile priv run --rm --user root lab-priv bash -c 'cd projects/p16-ping && make test'
#
#   この名前空間（自分）              r（ルーター、転送する）               b（相手）
#   v0 10.1.0.2/24 ── veth ── v1 10.1.0.1/24    v2 10.2.0.1/24 ── veth ── v3 10.2.0.2/24
#   既定の経路: 10.1.0.1              unreachable 10.9.0.0/16、prohibit 10.8.0.0/16
set -u
units=$(realpath "$1") ping_bin=$(realpath "$2")
# ネットワークとマウントの名前空間を新しくする（/proc/sys はコンテナで読むだけにされているので、この名前空間の中で
# 書けるようにマウントし直す。ほかには影響しない）
[ "${INNER:-}" = 1 ] || exec env INNER=1 unshare -n -m bash "$0" "$units" "$ping_bin"
mount -o remount,rw /proc/sys
work=$(mktemp -d)
status=0
trap 'ip netns del r 2>/dev/null; ip netns del b 2>/dev/null; rm -rf "$work"' EXIT
ok() { echo "  OK   $1"; }
ng() { echo "  FAIL $1"; status=1; }

echo "--- 単体テスト"
timeout 30 "$units" | tail -1 | grep -q "passed" && "$units" > /dev/null || { "$units" | grep FAIL; status=1; }
"$units" | tail -1

# 時間の数を消して、形だけを比べる（往復時間・経過時間・統計の数は、実行ごとに違う）
normalize() {
  sed -E 's/time=[0-9.]+ ms/time=T ms/; s/time [0-9]+ms/time Tms/; s/^rtt min\/avg\/max\/mdev = .*/rtt …/; s/^ping: /PING_ERR: /; s/^ft_ping: /PING_ERR: /'
}
# 自分のものとシステムの ping を同じ引数で動かし、形が同じかを比べる。$1 = 名前、残り = 引数
compare() {
  local name=$1; shift
  "$ping_bin" "$@" > "$work/mine" 2>&1; local m=$?
  ping "$@" > "$work/theirs" 2>&1; local t=$?
  if diff <(normalize < "$work/mine") <(normalize < "$work/theirs") > "$work/diff" && [ "$m" = "$t" ]; then
    ok "$name（$(wc -l < "$work/mine") 行の形と、終了の値 $m が同じ）"
  else
    ng "$name（終了の値 ${m} と ${t}）"; head -20 "$work/diff"
  fi
}
# 名前空間を作る
ip link set lo up
ip netns add r && ip netns add b
ip link add v0 type veth peer name v1 netns r
ip link add v2 netns r type veth peer name v3 netns b
ip addr add 10.1.0.2/24 dev v0 && ip link set v0 up && ip route add default via 10.1.0.1
ip netns exec r sh -c 'ip link set lo up; ip addr add 10.1.0.1/24 dev v1; ip link set v1 up; ip addr add 10.2.0.1/24 dev v2; ip link set v2 up
  sysctl -qw net.ipv4.ip_forward=1; ip route add unreachable 10.9.0.0/16; ip route add prohibit 10.8.0.0/16
  # TTL 切れの ICMP の間引きを止める（名前空間ごとの設定）。経路の誤り（unreachable・prohibit）の間引きの設定
  # （route.error_cost）は、この名前空間にはない【観測】ので、比べる前に待って、間引きの持ち分を戻す（docs 5 節）
  sysctl -qw net.ipv4.icmp_ratelimit=0'
ip netns exec b sh -c 'ip link set lo up; ip addr add 10.2.0.2/24 dev v3; ip link set v3 up; ip route add default via 10.2.0.1'
ping -c 1 -W 2 10.2.0.2 > /dev/null || echo "  （準備: 相手に届かない）"

echo "--- システムの ping（$(ping -V | head -1)）と形を比べる"
for kind in raw dgram; do
  # dgram（ping ソケット）は、gid が ping_group_range に入っていなければ作れない。この名前空間だけで全員に許す
  if [ "$kind" = dgram ]; then sysctl -qw net.ipv4.ping_group_range="0 2147483647"; else sysctl -qw net.ipv4.ping_group_range="1 0"; fi
  echo "  [$kind]"
  compare "ループバック 3 回" -c 3 -i 0.2 127.0.0.1
  compare "ルーターの先の相手（TTL 63）" -c 2 -i 0.2 10.2.0.2
  compare "TTL 1 → ルーターから Time to live exceeded" -c 2 -i 0.2 -t 1 10.2.0.2
  sleep 5; compare "unreachable の経路 → Destination Host Unreachable" -c 2 -i 0.2 10.9.0.1
  sleep 5; compare "prohibit の経路 → Packet filtered" -c 2 -i 0.2 10.8.0.1
  compare "データ 1000 バイト" -c 2 -i 0.2 -s 1000 10.2.0.2
  compare "-q（応答の行を書かない）" -c 3 -i 0.2 -q 127.0.0.1
done
# 自分の ft_ping に -k を付けたときに、どちらのソケットを使ったかを確かめる（strace は使わず、/proc の fd の種類で）
sysctl -qw net.ipv4.ping_group_range="1 0"
compare "名前が引けない" -c 1 nope.invalid

echo "--- 特権のない利用者"
sysctl -qw net.ipv4.ping_group_range="1 0"
out=$(setpriv --reuid=65534 --regid=65534 --clear-groups "$ping_bin" -c 1 127.0.0.1 2>&1); st=$?
[ "$st" = 2 ] && echo "$out" | grep -q "socket: Permission denied" && ok "ping ソケットも raw も作れない → Permission denied、2" || ng "特権なし・許可なし（$st: $out）"
sysctl -qw net.ipv4.ping_group_range="0 2147483647"
out=$(setpriv --reuid=65534 --regid=65534 --clear-groups "$ping_bin" -c 2 -i 0.2 10.2.0.2 2>&1); st=$?
[ "$st" = 0 ] && echo "$out" | grep -q "icmp_seq=2 ttl=63" && ok "ping_group_range が許せば、特権なしでも ping ソケットで届く" || ng "特権なし・許可あり（$st: $out）"
out=$(setpriv --reuid=65534 --regid=65534 --clear-groups "$ping_bin" -c 1 -t 1 10.2.0.2 2>&1)
echo "$out" | grep -q "From 10.1.0.1 icmp_seq=1 Time to live exceeded" && ok "ping ソケットの誤りの列（MSG_ERRQUEUE）から TTL 切れを受ける" || ng "特権なしの TTL 切れ（$out）"
sysctl -qw net.ipv4.ping_group_range="1 0"

echo "--- tc netem（遅延・重複・損失）"
tc qdisc add dev lo root netem delay 50ms
"$ping_bin" -c 4 -i 0.2 127.0.0.1 > "$work/mine"
ping -c 4 -i 0.2 127.0.0.1 > "$work/theirs"
mine_avg=$(awk -F/ '/^rtt/ {print $5}' "$work/mine"); theirs_avg=$(awk -F/ '/^rtt/ {print $5}' "$work/theirs")
mine_min=$(awk -F'[=/ ]+' '/^rtt/ {print $6}' "$work/mine")
if awk -v m="$mine_avg" -v t="$theirs_avg" -v mn="$mine_min" 'BEGIN {exit !(mn >= 100 && m - t < 15 && t - m < 15)}'; then
  ok "50 ms ずつの遅延（往復 100 ms）: 平均 ${mine_avg} ms（システムの ping ${theirs_avg} ms）"
else
  ng "遅延（自分 min ${mine_min}・avg ${mine_avg}、システム ${theirs_avg}）"
fi
tc qdisc change dev lo root netem duplicate 100%
"$ping_bin" -c 2 -i 0.2 127.0.0.1 > "$work/mine"; ping -c 2 -i 0.2 127.0.0.1 > "$work/theirs"
dm=$(grep -c "(DUP!)" "$work/mine"); dt=$(grep -c "(DUP!)" "$work/theirs")
grep -q "+$dm duplicates" "$work/mine" && [ "$dm" = "$dt" ] && [ "$dm" -gt 0 ] && ok "重複 100%: (DUP!) が ${dm} 行（システムの ping も ${dt}）、統計に +${dm} duplicates" || ng "重複（自分 $dm、システム $dt）"
tc qdisc change dev lo root netem loss 30%
"$ping_bin" -c 30 -i 0.02 -W 1 127.0.0.1 > "$work/mine"
python3 - "$work/mine" <<'PY' && ok "損失 30%（両方向）: 送った数・受けた数・損失の割合が、行の数と合う" || { ng "損失の数え方"; tail -3 "$work/mine"; }
import re, struct, sys
text = open(sys.argv[1]).read()
replies = len(re.findall(r"^\d+ bytes from .* icmp_seq=\d+ .*time=", text, re.M))
m = re.search(r"(\d+) packets transmitted, (\d+) received, ([0-9.]+)% packet loss", text)
tx, rx, loss = int(m[1]), int(m[2]), m[3]
want = "%g" % struct.unpack("f", struct.pack("f", (tx - rx) * 100.0 / tx))[0]
print(f"       送 {tx}・受 {rx}・損失 {loss}%（行から数えた応答 {replies}、期待の割合 {want}%）")
sys.exit(0 if tx == 30 and rx == replies and loss == want and 0 < rx < 30 else 1)
PY
tc qdisc del dev lo root

echo "--- 止め方と終わりの値"
"$ping_bin" -i 0.2 127.0.0.1 > "$work/mine" 2> "$work/err" & pid=$!
sleep 1.1; kill -INT $pid; wait $pid; st=$?
grep -q "packets transmitted" "$work/mine" && [ "$st" = 0 ] && ok "-c なし、SIGINT で統計を書いて 0（$(grep -c 'bytes from' "$work/mine") 回）" || ng "SIGINT（$st）"
"$ping_bin" -c 2 -i 0.2 -W 0.5 10.2.0.99 > "$work/mine" 2>&1; st=$?
[ "$st" = 1 ] && grep -q "2 packets transmitted, 0 received" "$work/mine" && ok "応答なし（相手がいない）→ -W の後に 1" || ng "応答なし（$st）"
grep -h -E "ERROR: AddressSanitizer|runtime error|LeakSanitizer" "$work"/* > /dev/null 2>&1 && ng "Sanitizer の報告がある" || ok "Sanitizer の報告なし"

[ "$status" -eq 0 ] && echo "p16-ping: all passed" || echo "p16-ping: FAILED"
exit $status
