// 読む順番 3/9
//   前に読む: src/pcap.rs
//   次に読む: src/ip.rs
//   このファイルが使う: src/bytes.rs、src/ip.rs（IPv4・IPv6）、src/tcp.rs（会話の表）
//   このファイルを使う: src/main.rs、tests/*.rs
//
// パケット 1 つを、tcpdump -nn の 1 行の形にする。層ごとに下から上へ渡していく:
//
//   Ethernet（14 バイト）─ type 0x0800 → IPv4 ─ proto 6  → TCP
//                        │                     ├ proto 17 → UDP ─ ポート 53 → DNS
//                        │                     └ proto 1  → ICMP
//                        ├ type 0x86dd → IPv6 ─ next header 6・17・58
//                        ├ type 0x0806 → ARP
//                        └ そのほか    → 知らない種類（中身を 16 進で表示）
//
// 記録が切れていたら（Buf が Err(Trunc) を返したら）、その時点の層の名前で " [|tcp]" のように書いて終わる。
// tcpdump は、層ごとの関数が ndo_protocol に名前を入れておき、切れたら longjmp で一番外に戻って、その名前を書く。
// ここでは longjmp の代わりに、? で Err(Trunc) を一番外（Printer::packet）まで返す。

use std::fmt::Write as _;

use crate::bytes::{Buf, Trunc};
use crate::ip;
use crate::tcp::Conversations;

/// 1 行を組み立てる途中の状態
pub struct Ctx {
    pub out: String,
    /// 今読んでいる層の名前（切れたときに " [|名前]" と書く）
    pub proto: &'static str,
}

impl Ctx {
    pub fn push(&mut self, s: &str) {
        self.out.push_str(s);
    }
}

/// パケットをまたいで持つ状態（TCP の相対の番号のための、会話ごとの最初の番号）
#[derive(Default)]
pub struct Printer {
    conversations: Conversations,
}

impl Printer {
    pub fn new() -> Self {
        Self::default()
    }

    /// 1 つのパケット（Ethernet のフレーム）を 1 行にする。時刻は付けない（main が付ける）。
    ///   data: 記録されたバイト、wire_len: 回線の上の長さ
    ///   例: ARP の問い合わせ 42 バイト → "ARP, Request who-has 10.7.0.2 tell 10.7.0.1, length 28"
    pub fn packet(&mut self, data: &[u8], wire_len: u32) -> String {
        let mut ctx = Ctx {
            out: String::new(),
            proto: "ether",
        };
        if ether(&mut ctx, &mut self.conversations, Buf::new(data), wire_len).is_err() {
            let _ = write!(ctx.out, " [|{}]", ctx.proto);
        }
        ctx.out
    }
}

/// Ethernet: 宛先 6・送り元 6・type 2 バイト
fn ether(
    ctx: &mut Ctx,
    conv: &mut Conversations,
    buf: Buf<'_>,
    wire_len: u32,
) -> Result<(), Trunc> {
    let dst = buf.bytes(0, 6)?;
    let src = buf.bytes(6, 6)?;
    let etype = buf.u16(12)?;
    let payload = buf.from(14);
    let length = wire_len.saturating_sub(14);
    match etype {
        0x0800 => ip::ipv4(ctx, conv, payload, length),
        0x86dd => ip::ipv6(ctx, conv, payload, length),
        0x0806 => arp(ctx, payload, length),
        _ => {
            // 知らない種類: tcpdump は、Ethernet の頭を書き、中身を 16 進で並べる
            //   "02:00:00:00:00:01 > 02:00:00:00:00:02, ethertype Unknown (0x88b5), length 34: "
            let _ = write!(ctx.out, "{} > {}, ", mac(src), mac(dst));
            if etype < 0x0600 {
                // 0x0600 より小さければ type ではなく長さ（IEEE 802.3 の形）。この課題では中身を解かない
                let _ = write!(ctx.out, "802.3, length {wire_len}: ");
            } else {
                let _ = write!(
                    ctx.out,
                    "ethertype Unknown (0x{etype:04x}), length {wire_len}: "
                );
            }
            hexdump(ctx, payload.as_slice());
            Ok(())
        }
    }
}

/// 6 バイトの Ethernet のアドレス（例: a6:f1:18:8a:48:dc）
pub fn mac(b: &[u8]) -> String {
    b.iter()
        .map(|x| format!("{x:02x}"))
        .collect::<Vec<_>>()
        .join(":")
}

/// tcpdump の 16 進と文字の並び（1 行 16 バイト、2 バイトずつ空白で区切る、印字できない文字は "."）
///   例: 20 バイトの 0 →
///   "\n\t0x0000:  0000 0000 0000 0000 0000 0000 0000 0000  ................"
///   "\n\t0x0010:  0000 0000                                ...."
pub fn hexdump(ctx: &mut Ctx, data: &[u8]) {
    for (line, chunk) in data.chunks(16).enumerate() {
        let hex: Vec<String> = chunk
            .chunks(2)
            .map(|p| p.iter().map(|b| format!("{b:02x}")).collect())
            .collect();
        let ascii: String = chunk
            .iter()
            .map(|&b| {
                if (0x20..0x7f).contains(&b) {
                    b as char
                } else {
                    '.'
                }
            })
            .collect();
        // 16 進の欄の幅は 39 文字（"xxxx " × 8 − 最後の空白）。足りない分は空白で埋める
        let _ = write!(
            ctx.out,
            "\n\t0x{:04x}:  {:<39}  {}",
            line * 16,
            hex.join(" "),
            ascii
        );
    }
}

/// ARP（Ethernet と IPv4 の組だけ）。
///   問い合わせ: "ARP, Request who-has 10.7.0.2 tell 10.7.0.1, length 28"
///   返事:       "ARP, Reply 10.7.0.2 is-at a6:f1:18:8a:48:dc, length 28"
///
///   ARP の中身（28 バイト）
///   ┌ hw 種類 2 ┬ proto 種類 2 ┬ hw 長さ 1 ┬ proto 長さ 1 ┬ op 2 ┬ 送り手 MAC 6 ┬ 送り手 IP 4 ┬ 相手 MAC 6 ┬ 相手 IP 4 ┐
fn arp(ctx: &mut Ctx, buf: Buf<'_>, length: u32) -> Result<(), Trunc> {
    ctx.proto = "arp";
    ctx.push("ARP, ");
    let (hw, pro, hlen, plen) = (buf.u16(0)?, buf.u16(2)?, buf.u8(4)?, buf.u8(5)?);
    if hw != 1 || pro != 0x0800 || hlen != 6 || plen != 4 {
        // この課題で解かない組み合わせ（tcpdump はもっと多くを解く）
        let _ = write!(
            ctx.out,
            "hardware {hw}, protocol 0x{pro:04x}, length {length}"
        );
        return Ok(());
    }
    let op = buf.u16(6)?;
    let sha = buf.bytes(8, 6)?;
    let spa = ipv4_addr(buf.bytes(14, 4)?);
    let tha = buf.bytes(18, 6)?;
    let tpa = ipv4_addr(buf.bytes(24, 4)?);
    match op {
        1 => {
            let _ = write!(ctx.out, "Request who-has {tpa}");
            // 相手の MAC が 0 でなければ、それも書く（tcpdump の isnonzero の扱い）
            if tha.iter().any(|&b| b != 0) {
                let _ = write!(ctx.out, " ({})", mac(tha));
            }
            let _ = write!(ctx.out, " tell {spa}, length {length}");
        }
        2 => {
            let _ = write!(ctx.out, "Reply {spa} is-at {}, length {length}", mac(sha));
        }
        other => {
            let _ = write!(ctx.out, "Unknown opcode {other}, length {length}");
        }
    }
    Ok(())
}

pub fn ipv4_addr(b: &[u8]) -> std::net::Ipv4Addr {
    let mut a = [0u8; 4];
    for (dst, src) in a.iter_mut().zip(b) {
        *dst = *src;
    }
    std::net::Ipv4Addr::from(a)
}
