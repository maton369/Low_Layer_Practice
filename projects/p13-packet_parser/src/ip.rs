// 読む順番 4/9
//   前に読む: src/print.rs
//   次に読む: src/tcp.rs
//   このファイルが使う: src/bytes.rs、src/tcp.rs、src/dns.rs
//   このファイルを使う: src/print.rs
//
// IPv4・IPv6 と、その上の UDP・ICMP。
//
//   IPv4 のヘッダ（20 バイト + オプション）
//   0      4      8              16                              32 ビット
//   ┌──────┬──────┬──────────────┬───────────────────────────────┐
//   │ 版 4 │ IHL  │ TOS          │ 全体の長さ                    │  IHL: ヘッダの長さ ÷ 4（5〜15 → 20〜60 バイト）
//   ├──────┴──────┴──────────────┼──────┬────────────────────────┤
//   │ ID                         │ 印   │ 断片の位置（÷ 8）      │
//   ├─────────────┬──────────────┼──────┴────────────────────────┤
//   │ TTL         │ proto        │ チェックサム                  │
//   ├─────────────┴──────────────┴───────────────────────────────┤
//   │ 送り元                                                      │
//   │ 宛先                                                        │
//   │ オプション（IHL > 5 のとき、(IHL − 5) × 4 バイト）          │
//   └────────────────────────────────────────────────────────────┘
//
// ヘッダの長さは、オプションの分だけ変わる。上の層（TCP・UDP）の始まりは、IHL × 4 から（20 と決めつけない）。

use std::fmt::Write as _;
use std::net::Ipv6Addr;

use crate::bytes::{Buf, Trunc};
use crate::dns;
use crate::print::{Ctx, ipv4_addr};
use crate::tcp::{self, Conversations};

/// 送り元と宛先（TCP の会話の表のキーと、表示に使う）
#[derive(Clone, Copy)]
pub enum Addrs {
    V4([u8; 4], [u8; 4]),
    V6([u8; 16], [u8; 16]),
}

impl Addrs {
    pub fn src(&self) -> String {
        match self {
            Addrs::V4(s, _) => ipv4_addr(s).to_string(),
            // 【仕様】std の Ipv6Addr の表示は RFC 5952 の短い形（0 の続きを :: にまとめる）。tcpdump が使う
            // inet_ntop と同じ形になる【観測（fixtures の ::1・fe80::1・2001:db8::7）】
            Addrs::V6(s, _) => Ipv6Addr::from(*s).to_string(),
        }
    }
    pub fn dst(&self) -> String {
        match self {
            Addrs::V4(_, d) => ipv4_addr(d).to_string(),
            Addrs::V6(_, d) => Ipv6Addr::from(*d).to_string(),
        }
    }
    /// 会話の表のキーに使う、生のバイト（送り元・宛先）
    pub fn raw(&self) -> (&[u8], &[u8]) {
        match self {
            Addrs::V4(s, d) => (s, d),
            Addrs::V6(s, d) => (s, d),
        }
    }
}

fn array<const N: usize>(b: &[u8]) -> [u8; N] {
    let mut a = [0u8; N];
    for (dst, src) in a.iter_mut().zip(b) {
        *dst = *src;
    }
    a
}

// 例: オプション付き（IHL 6）の TCP の SYN
//   版 4、IHL 6 → ヘッダ 24 バイト。全体の長さ 44 → 上の層は 44 − 24 = 20 バイト（TCP のヘッダだけ）
//   "IP " + tcp::print の "10.0.0.1.1000 > 10.0.0.2.2000: Flags [S], seq 100, win 1000, length 0"
pub fn ipv4(
    ctx: &mut Ctx,
    conv: &mut Conversations,
    buf: Buf<'_>,
    length: u32,
) -> Result<(), Trunc> {
    ctx.proto = "ip";
    ctx.push("IP ");
    // tcpdump の ND_ICHECK: 形が壊れていれば " [何 値 比べ 値] (invalid)" と書いて終わる
    if length < 20 {
        let _ = write!(ctx.out, " [length {length} < 20] (invalid)");
        return Ok(());
    }
    let first = buf.u8(0)?;
    let version = first >> 4;
    if version != 4 {
        let _ = write!(ctx.out, " [version {version} != 4] (invalid)");
        return Ok(());
    }
    let hlen = u32::from(first & 0x0f) * 4;
    if hlen < 20 {
        let _ = write!(ctx.out, " [header length {hlen} < 20] (invalid)");
        return Ok(());
    }
    let mut len = u32::from(buf.u16(2)?);
    if len > length {
        // 全体の長さが、回線の上の長さより大きい。書いて、続けて読む（tcpdump と同じ）
        let _ = write!(ctx.out, "[total length {len} > length {length}] (invalid) ");
    }
    if len == 0 {
        len = length; // 0 は、送信の分割をカードに任せた（TSO）ときの記録と推測して、回線の長さを使う（tcpdump と同じ）
    }
    if len < hlen {
        let _ = write!(
            ctx.out,
            "[total length {len} < header length {hlen}] (invalid)"
        );
        return Ok(());
    }
    buf.bytes(0, 20)?; // 固定の 20 バイトが記録されているか（なければ [|ip]）
    // 全体の長さより後ろ（Ethernet の詰め物）を、上の層に見せない
    let buf = buf.limit(len.min(length) as usize);
    let payload_len = len - hlen;
    let frag = buf.u16(6)?;
    let proto = buf.u8(9)?;
    let addrs = Addrs::V4(array(buf.bytes(12, 4)?), array(buf.bytes(16, 4)?));
    if frag & 0x1fff != 0 {
        // 2 つ目以降の断片: 上の層のヘッダは最初の断片にしかないので、proto の番号だけ
        let _ = write!(
            ctx.out,
            "{} > {}: ip-proto-{proto}",
            addrs.src(),
            addrs.dst()
        );
        return Ok(());
    }
    if !buf.has(0, hlen as usize) {
        let _ = write!(
            ctx.out,
            " [remaining caplen({}) < header length({hlen})]",
            buf.len()
        );
        return Err(Trunc);
    }
    demux(
        ctx,
        conv,
        buf.from(hlen as usize),
        payload_len,
        proto,
        addrs,
    )
}

// 例: ::1 → ::1 の TCP。"IP6 " + "::1.44870 > ::1.9000: Flags [S], …"
//   IPv6 のヘッダは 40 バイトで固定（オプションは「拡張ヘッダ」として、後ろに鎖のように付く。この課題では解かない）
pub fn ipv6(
    ctx: &mut Ctx,
    conv: &mut Conversations,
    buf: Buf<'_>,
    length: u32,
) -> Result<(), Trunc> {
    ctx.proto = "ip6";
    ctx.push("IP6 ");
    if length < 40 {
        let _ = write!(ctx.out, " [length {length} < 40] (invalid)");
        return Ok(());
    }
    let version = buf.u8(0)? >> 4;
    if version != 6 {
        let _ = write!(ctx.out, " [version {version} != 6] (invalid)");
        return Ok(());
    }
    let payload_len = u32::from(buf.u16(4)?);
    let next = buf.u8(6)?;
    let addrs = Addrs::V6(array(buf.bytes(8, 16)?), array(buf.bytes(24, 16)?));
    let total = payload_len + 40;
    if total > length {
        let _ = write!(
            ctx.out,
            "[header+payload length {total} > length {length}] (invalid) "
        );
    }
    let buf = buf.limit(total.min(length) as usize);
    demux(ctx, conv, buf.from(40), payload_len, next, addrs)
}

fn demux(
    ctx: &mut Ctx,
    conv: &mut Conversations,
    buf: Buf<'_>,
    length: u32,
    proto: u8,
    addrs: Addrs,
) -> Result<(), Trunc> {
    match (proto, addrs) {
        (6, _) => tcp::print(ctx, conv, buf, length, addrs),
        (17, _) => udp(ctx, buf, length, addrs),
        (1, Addrs::V4(..)) => icmp(ctx, buf, length, addrs),
        (58, Addrs::V6(..)) => icmp6(ctx, buf, length, addrs),
        _ => {
            // この課題で解かない proto（IPv6 の拡張ヘッダを含む）
            let _ = write!(
                ctx.out,
                "{} > {}: ip-proto-{proto} {length}",
                addrs.src(),
                addrs.dst()
            );
            Ok(())
        }
    }
}

// 例: 10.0.0.1:5000 → 10.0.0.2:9999、中身 4 バイト → "10.0.0.1.5000 > 10.0.0.2.9999: UDP, length 4"
//     ポート 53 → DNS（dns::print）
fn udp(ctx: &mut Ctx, buf: Buf<'_>, length: u32, addrs: Addrs) -> Result<(), Trunc> {
    ctx.proto = "udp";
    let ports = |ctx: &mut Ctx, s: u16, d: u16| {
        let _ = write!(ctx.out, "{}.{s} > {}.{d}: ", addrs.src(), addrs.dst());
    };
    if !buf.has(2, 2) {
        let _ = write!(ctx.out, "{} > {}: ", addrs.src(), addrs.dst());
        return Err(Trunc);
    }
    let (sport, dport) = (buf.u16(0)?, buf.u16(2)?);
    if length < 8 {
        ports(ctx, sport, dport);
        let _ = write!(ctx.out, "truncated-udp {length}");
        return Ok(());
    }
    ports(ctx, sport, dport);
    let mut ulen = u32::from(buf.u16(4)?);
    if ulen < 8 {
        let _ = write!(ctx.out, "truncated-udplength {ulen}");
        return Ok(());
    }
    ulen -= 8;
    let wire = length - 8; // IP から見た、UDP の中身の長さ
    if sport == 53 || dport == 53 {
        return dns::print(ctx, buf.from(8), wire.min(ulen));
    }
    // UDP の長さの欄が、IP から見た長さより大きい（欄が嘘をついている）
    if ulen > wire {
        let _ = write!(ctx.out, "UDP, bad length {ulen} > {wire}");
    } else {
        let _ = write!(ctx.out, "UDP, length {ulen}");
    }
    Ok(())
}

// 例: echo request → "10.0.0.1 > 10.0.0.2: ICMP echo request, id 44, seq 1, length 64"
//     ポートに届かない（type 3 code 3）→ 中の IP と UDP を読み、"ICMP 10.0.0.2 udp port 9999 unreachable, length 40"
fn icmp(ctx: &mut Ctx, buf: Buf<'_>, length: u32, addrs: Addrs) -> Result<(), Trunc> {
    ctx.proto = "icmp";
    let _ = write!(ctx.out, "{} > {}: ICMP ", addrs.src(), addrs.dst());
    let (kind, code) = (buf.u8(0)?, buf.u8(1)?);
    match (kind, code) {
        (0 | 8, _) => {
            let name = if kind == 8 {
                "echo request"
            } else {
                "echo reply"
            };
            let _ = write!(
                ctx.out,
                "{name}, id {}, seq {}, length {length}",
                buf.u16(4)?,
                buf.u16(6)?
            );
        }
        (3, 0..=3) => {
            // 中に、届かなかったパケットの IP のヘッダと、上の層の先頭 8 バイトが入っている
            let inner = buf.from(8);
            let ihl = usize::from(inner.u8(0)? & 0x0f) * 4;
            let dst = ipv4_addr(inner.bytes(16, 4)?);
            match code {
                0 => {
                    let _ = write!(ctx.out, "net {dst} unreachable");
                }
                1 => {
                    let _ = write!(ctx.out, "host {dst} unreachable");
                }
                2 => {
                    let _ = write!(ctx.out, "{dst} protocol {} unreachable", inner.u8(9)?);
                }
                _ => {
                    let p = match inner.u8(9)? {
                        6 => "tcp",
                        17 => "udp",
                        _ => "proto",
                    };
                    let _ = write!(
                        ctx.out,
                        "{dst} {p} port {} unreachable",
                        inner.u16(ihl + 2)?
                    );
                }
            }
            let _ = write!(ctx.out, ", length {length}");
        }
        _ => {
            let _ = write!(ctx.out, "type-#{kind}, length {length}");
        }
    }
    Ok(())
}

// 例: echo request → "fe80::1 > fe80::2: ICMP6, echo request, id 1, seq 1, length 64"
fn icmp6(ctx: &mut Ctx, buf: Buf<'_>, length: u32, addrs: Addrs) -> Result<(), Trunc> {
    ctx.proto = "icmp6";
    let _ = write!(ctx.out, "{} > {}: ICMP6, ", addrs.src(), addrs.dst());
    match buf.u8(0)? {
        128 => {
            let _ = write!(
                ctx.out,
                "echo request, id {}, seq {}, length {length}",
                buf.u16(4)?,
                buf.u16(6)?
            );
        }
        129 => {
            let _ = write!(
                ctx.out,
                "echo reply, id {}, seq {}, length {length}",
                buf.u16(4)?,
                buf.u16(6)?
            );
        }
        other => {
            let _ = write!(ctx.out, "type {other}, length {length}");
        }
    }
    Ok(())
}
