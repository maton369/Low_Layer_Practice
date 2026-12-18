"""壊れた・特殊なパケットを並べた pcap を作る（tcpdump の表示と比べるため。記録では作れない形を、手で組む）。
使い方: python3 craft.py <出力の pcap>
"""
import struct
import sys

def csum(data):
    if len(data) % 2:
        data += b"\0"
    s = sum(struct.unpack(f"!{len(data) // 2}H", data))
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return ~s & 0xFFFF

def eth(payload, etype=0x0800):
    return b"\x02\0\0\0\0\x02" + b"\x02\0\0\0\0\x01" + struct.pack("!H", etype) + payload

def ipv4(payload, proto, src="10.0.0.1", dst="10.0.0.2", ihl=5, total=None, frag=0, options=b""):
    total = 20 + len(options) + len(payload) if total is None else total
    hdr = struct.pack("!BBHHHBBH4s4s", 0x40 | ihl, 0, total, 1, frag, 64, proto, 0,
                      bytes(map(int, src.split("."))), bytes(map(int, dst.split("."))))
    hdr = hdr[:10] + struct.pack("!H", csum(hdr + options)) + hdr[12:]
    return hdr + options + payload

def tcp(sport, dport, seq, ack, flags, payload=b"", doff=5, options=b""):
    return struct.pack("!HHIIBBHHH", sport, dport, seq, ack, doff << 4, flags, 1000, 0, 0) + options + payload

def udp(sport, dport, payload):
    return struct.pack("!HHHH", sport, dport, 8 + len(payload), 0) + payload

def ipv6(payload, nh, src=b"\xfe\x80" + b"\0" * 13 + b"\x01", dst=b"\xfe\x80" + b"\0" * 13 + b"\x02"):
    return struct.pack("!IHBB", 6 << 28, len(payload), nh, 64) + src + dst + payload

packets = [
    # 1. IPv4 のオプション付き（IHL 6 = 24 バイト）。TCP の SYN
    eth(ipv4(tcp(1000, 2000, 100, 0, 0x02), 6, ihl=6, options=b"\x01\x01\x01\x00")),
    # 2. IHL が 4（20 バイトより短い）
    eth(ipv4(tcp(1000, 2000, 100, 0, 0x02), 6, ihl=4)),
    # 3. 全体の長さが、記録された長さより大きい
    eth(ipv4(udp(5000, 9999, b"abcd"), 17, total=200)),
    # 4. TCP の data offset が 4（20 バイトより短い）
    eth(ipv4(tcp(1000, 2000, 100, 0, 0x02, doff=4), 6)),
    # 5. UDP（知らないポート）
    eth(ipv4(udp(5000, 9999, b"abcd"), 17)),
    # 6. DNS の問い合わせで、名前の圧縮のポインターが自分を指す（無限ループの罠）
    eth(ipv4(udp(5000, 53, struct.pack("!HHHHHH", 7, 0x0100, 1, 0, 0, 0) + b"\xc0\x0c" + b"\x00\x01\x00\x01"), 17)),
    # 7. 2 つ目以降の断片（offset 185 × 8）
    eth(ipv4(b"x" * 16, 17, frag=185)),
    # 8. 知らない ethertype
    eth(b"\x00" * 20, etype=0x88B5),
    # 9. Ethernet のヘッダより短い
    b"\x02\0\0\0\0\x02\x02\0",
    # 10. IPv6 の UDP
    eth(ipv6(udp(5000, 9999, b"hi"), 17), etype=0x86DD),
    # 11. TCP の SACK 付き（会話の途中なので、番号はそのまま）と、知らないオプション
    eth(ipv4(tcp(3000, 4000, 500, 900, 0x10, doff=8, options=b"\x01\x01\x05\x0a" + struct.pack("!II", 1000, 1010) + b"\xfe\x02"), 6)),
    # 12. ICMP の宛先に届かない（ポート）
    eth(ipv4(b"\x03\x03\x00\x00\x00\x00\x00\x00" + ipv4(udp(5000, 9999, b"abcd"), 17), 1)),
    # 13. UDP なのに、IP の中身が 4 バイト（UDP のヘッダの 8 バイトに足りない）
    eth(ipv4(b"\x13\x88\x27\x0f", 17)),
    # 14. 1 つ目のオプション（mss）の中身の途中で記録が切れる（記録 = 先頭の 14 + 20 + 20 + 3 バイト）
    (eth(ipv4(tcp(1000, 2000, 100, 0, 0x02, doff=6, options=b"\x02\x04\x05\xb4"), 6)), 57),
]

with open(sys.argv[1], "wb") as f:
    f.write(struct.pack("<IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))  # pcap のファイルの頭（リトルエンディアン、µs）
    for i, p in enumerate(packets):
        # (フレーム, 記録した長さ) なら、先頭の分だけを記録したことにする（回線の長さはフレーム全体）
        frame, caplen = p if isinstance(p, tuple) else (p, len(p))
        f.write(struct.pack("<IIII", 1700000000 + i, 1000 * i, caplen, len(frame)) + frame[:caplen])
