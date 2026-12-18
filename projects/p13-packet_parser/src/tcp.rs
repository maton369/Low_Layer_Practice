// 読む順番 5/9
//   前に読む: src/ip.rs
//   次に読む: src/dns.rs
//   このファイルが使う: src/bytes.rs、src/ip.rs（Addrs）
//   このファイルを使う: src/ip.rs、src/print.rs（Conversations を持つ）
//
// TCP のヘッダ（20 バイト + オプション）
//   0               16              32 ビット
//   ┌───────────────┬───────────────┐
//   │ 送り元ポート  │ 宛先ポート    │
//   ├───────────────┴───────────────┤
//   │ seq                           │
//   │ ack                           │
//   ├────┬────┬─────┬───────────────┤
//   │ off│予約│ 印  │ 窓            │  off: ヘッダの長さ ÷ 4（5〜15）。印: CWR ECE URG ACK PSH RST SYN FIN
//   ├────┴────┴─────┼───────────────┤
//   │ チェックサム  │ 緊急ポインター│
//   ├───────────────┴───────────────┤
//   │ オプション（(off − 5) × 4 バイト）│
//   └───────────────────────────────┘
//
// tcpdump の相対の番号: 会話（両方向で 1 つ）ごとに、最初に見た seq と ack を覚え、後のパケットでは差を表示する。
//   SYN（ACK なし）     → そのまま（seq 2019636642）
//   SYN+ACK             → 会話を新しく覚える。表示はそのまま（seq 175711850, ack 2019636643）
//   それ以降の ACK 付き → 覚えた値との差（seq 1:5, ack 1）
// 2 つの向きを 1 つの会話として覚えるため、ポートの大きい方を「逆向き」と決める（rev）。

use std::collections::HashMap;
use std::fmt::Write as _;

use crate::bytes::{Buf, Trunc};
use crate::ip::Addrs;
use crate::print::Ctx;

const FIN: u8 = 0x01;
const SYN: u8 = 0x02;
const RST: u8 = 0x04;
const ACK: u8 = 0x10;
const URG: u8 = 0x20;

/// 印の文字（tcpdump の tcp_flag_values と同じ順番。ACK は "."）
const FLAG_NAMES: [(u8, &str); 8] = [
    (FIN, "F"),
    (SYN, "S"),
    (RST, "R"),
    (0x08, "P"),
    (ACK, "."),
    (URG, "U"),
    (0x40, "E"),
    (0x80, "W"),
];

#[derive(Hash, PartialEq, Eq)]
struct Key {
    src: Vec<u8>,
    dst: Vec<u8>,
    ports: u32,
}

/// 会話ごとの最初の番号（seq は「正の向き」の最初の seq、ack は「逆の向き」の最初の seq）
#[derive(Default)]
pub struct Conversations {
    table: HashMap<Key, (u32, u32)>,
}

impl Conversations {
    /// tcpdump の print-tcp.c と同じ手順で、seq・ack を相対にする。返り値: (seq, ack, 会話の seq, 会話の ack, rev)
    ///   例: 127.0.0.1:42504 → :9000 の SYN+ACK の後、42504 から seq 2019636643・ack 175711851
    ///       ポート 42504 > 9000 なので rev。覚えた (seq 175711850, ack 2019636642) → 表示 seq 1, ack 1
    fn relative(
        &mut self,
        addrs: &Addrs,
        sport: u16,
        dport: u16,
        seq: u32,
        ack: u32,
        flags: u8,
    ) -> (u32, u32, u32, u32, bool) {
        let (src, dst) = addrs.raw();
        let rev = sport > dport || (sport == dport && src > dst);
        let key = if rev {
            Key {
                src: dst.to_vec(),
                dst: src.to_vec(),
                ports: (u32::from(dport) << 16) | u32::from(sport),
            }
        } else {
            Key {
                src: src.to_vec(),
                dst: dst.to_vec(),
                ports: (u32::from(sport) << 16) | u32::from(dport),
            }
        };
        let known = self.table.get(&key).copied();
        let (base, shown_seq, shown_ack) = match known {
            Some(base) if flags & SYN == 0 => {
                // 知っている会話: 差を表示する（C の符号なしの引き算と同じく、2^32 で一周する）
                let (s, a) = if rev {
                    (seq.wrapping_sub(base.1), ack.wrapping_sub(base.0))
                } else {
                    (seq.wrapping_sub(base.0), ack.wrapping_sub(base.1))
                };
                (base, s, a)
            }
            _ => {
                // 新しい会話（または SYN で始め直し）: 覚えて、そのまま表示する
                let base = if rev {
                    (ack.wrapping_sub(1), seq)
                } else {
                    (seq, ack.wrapping_sub(1))
                };
                self.table.insert(key, base);
                (base, seq, ack)
            }
        };
        (shown_seq, shown_ack, base.0, base.1, rev)
    }
}

// 例: tcp4.pcap の 4 つ目
//   "127.0.0.1.42504 > 127.0.0.1.9000: Flags [P.], seq 1:5, ack 1, win 64,
//    options [nop,nop,TS val 4197991498 ecr 3828219823], length 4"
pub fn print(
    ctx: &mut Ctx,
    conv: &mut Conversations,
    buf: Buf<'_>,
    length: u32,
    addrs: Addrs,
) -> Result<(), Trunc> {
    ctx.proto = "tcp";
    if !buf.has(2, 2) {
        let _ = write!(ctx.out, "{} > {}: [|tcp]", addrs.src(), addrs.dst());
        return Ok(());
    }
    let (sport, dport) = (buf.u16(0)?, buf.u16(2)?);
    let _ = write!(
        ctx.out,
        "{}.{sport} > {}.{dport}: ",
        addrs.src(),
        addrs.dst()
    );
    buf.bytes(0, 20)?;
    let hlen = u32::from(buf.u8(12)? >> 4) * 4;
    if hlen < 20 {
        let _ = write!(
            ctx.out,
            " tcp {} [bad hdr length {hlen} - too short, < 20]",
            length.wrapping_sub(hlen)
        );
        return Ok(());
    }
    let (seq, ack, win, urp, flags) = (
        buf.u32(4)?,
        buf.u32(8)?,
        buf.u16(14)?,
        buf.u16(18)?,
        buf.u8(13)?,
    );
    let names: String = FLAG_NAMES
        .iter()
        .filter(|(bit, _)| flags & bit != 0)
        .map(|(_, n)| *n)
        .collect();
    let _ = write!(
        ctx.out,
        "Flags [{}]",
        if names.is_empty() { "none" } else { &names }
    );

    let (seq, ack, thseq, thack, rev) = if flags & ACK != 0 {
        conv.relative(&addrs, sport, dport, seq, ack, flags)
    } else {
        (seq, ack, 0, 0, false)
    };
    if hlen > length {
        let _ = write!(ctx.out, " [bad hdr length {hlen} - too long, > {length}]");
        return Ok(());
    }
    let length = length - hlen; // 中身のバイト数
    if length > 0 || flags & (SYN | FIN | RST) != 0 {
        let _ = write!(ctx.out, ", seq {seq}");
        if length > 0 {
            let _ = write!(ctx.out, ":{}", seq.wrapping_add(length));
        }
    }
    if flags & ACK != 0 {
        let _ = write!(ctx.out, ", ack {ack}");
    }
    let _ = write!(ctx.out, ", win {win}");
    if flags & URG != 0 {
        let _ = write!(ctx.out, ", urg {urp}");
    }
    if hlen > 20
        && !options(
            ctx,
            buf.from(20),
            hlen - 20,
            if rev { thseq } else { thack },
        )?
    {
        return Ok(()); // オプションの途中で切れた・壊れていた（もう書いた）
    }
    let _ = write!(ctx.out, ", length {length}");
    Ok(())
}

/// オプションを " , options [mss 65495,sackOK,TS val 1 ecr 0,nop,wscale 10]" の形で書く。
/// 続きを書いてよければ Ok(true)。中身が記録されていない・長さが壊れていて、ここで行を終えたら Ok(false)。
/// 種類と長さの 1 バイトが記録されていなければ Err(Trunc)（tcpdump の GET_U_1 の失敗 → 外側で " [|tcp]"）。
///
///   例: [02 04 ff d7][04 02][08 0a 〈8 バイト〉][01][03 03 0a]（20 バイト）
///   回 | 種類 | 長さ | 書くもの            | 残り（hlen）
///   1  | 2    | 4    | "mss 65495"         | 16
///   2  | 4    | 2    | ",sackOK"           | 14
///   3  | 8    | 10   | ",TS val … ecr …"   | 4
///   4  | 1    | （1）| ",nop"              | 3
///   5  | 3    | 3    | ",wscale 10"        | 0 → "]"
fn options(ctx: &mut Ctx, buf: Buf<'_>, mut hlen: u32, sack_base: u32) -> Result<bool, Trunc> {
    ctx.push(", options [");
    let mut sep = false;
    let mut cp = 0usize;
    while hlen > 0 {
        if sep {
            ctx.push(",");
        }
        let opt = buf.u8(cp)?;
        cp += 1;
        // 種類 0（終わり）と 1（何もしない）は 1 バイトだけ。ほかは長さの 1 バイトが続く（種類と長さを含めた長さ）
        let len = if opt <= 1 {
            1
        } else {
            let l = u32::from(buf.u8(cp)?);
            cp += 1;
            if l < 2 || l > hlen {
                return bad(ctx, sep);
            }
            hlen -= 1;
            l
        };
        hlen -= 1;
        let name = match opt {
            0 => "eol".to_string(),
            1 => "nop".to_string(),
            2 => "mss".to_string(),
            3 => "wscale".to_string(),
            4 => "sackOK".to_string(),
            5 => "sack".to_string(),
            6 => "echo".to_string(),
            7 => "echoreply".to_string(),
            8 => "TS".to_string(),
            11 => "cc".to_string(),
            12 => "ccnew".to_string(),
            13 => "ccecho".to_string(),
            20 => "scps".to_string(),
            19 => "md5".to_string(),
            28 => "uto".to_string(),
            29 => "tcp-ao".to_string(),
            30 => "mptcp".to_string(),
            34 => "tfo".to_string(),
            254 => "exp".to_string(),
            n => format!("unknown-{n}"),
        };
        ctx.push(&name);
        // 中身の datalen バイトが、ヘッダの中にあるか（なければ壊れている）と、記録されているか（なければ切れている）
        // ">"・"]" を付けるのは、1 つ目のオプションより後のときだけ（tcpdump の ch != '\0'）。
        // 1 つ目では sep がまだ偽（区切りの "," を書く前）
        let first = !sep;
        let check = |ctx: &mut Ctx, need: u32| -> Option<bool> {
            if need > hlen {
                return Some(bad(ctx, !first).unwrap_or(false));
            }
            if !buf.has(cp, need as usize) {
                // tcpdump の LENCHECK → trunc: " [|tcp]" と、2 つ目以降のオプションなら ">"（print-tcp.c の trunc:）
                ctx.push(if first { " [|tcp]" } else { " [|tcp]>" });
                return Some(false);
            }
            None
        };
        let datalen: u32 = match opt {
            2 => {
                if let Some(r) = check(ctx, 2) {
                    return Ok(r);
                }
                let _ = write!(ctx.out, " {}", buf.u16(cp)?);
                2
            }
            3 => {
                if let Some(r) = check(ctx, 1) {
                    return Ok(r);
                }
                let _ = write!(ctx.out, " {}", buf.u8(cp)?);
                1
            }
            5 => {
                // SACK: 受け取った範囲の組（左端・右端、それぞれ 4 バイト）。会話の最初の番号との差で書く
                let datalen = len - 2;
                if datalen % 8 != 0 {
                    ctx.push(" invalid sack");
                } else {
                    let _ = write!(ctx.out, " {} ", datalen / 8);
                    let mut i = 0;
                    while i < datalen {
                        if let Some(r) = check(ctx, i + 8) {
                            return Ok(r);
                        }
                        let s = buf.u32(cp + i as usize)?.wrapping_sub(sack_base);
                        let e = buf.u32(cp + i as usize + 4)?.wrapping_sub(sack_base);
                        let _ = write!(ctx.out, "{{{s}:{e}}}");
                        i += 8;
                    }
                }
                datalen
            }
            8 => {
                if let Some(r) = check(ctx, 8) {
                    return Ok(r);
                }
                let _ = write!(ctx.out, " val {} ecr {}", buf.u32(cp)?, buf.u32(cp + 4)?);
                8
            }
            6 | 7 | 11 | 12 | 13 => {
                if let Some(r) = check(ctx, 4) {
                    return Ok(r);
                }
                let _ = write!(ctx.out, " {}", buf.u32(cp)?);
                4
            }
            0 | 1 | 4 => 0,
            _ => {
                // 知らない（または解かない）オプション: 中身を 16 進で
                let datalen = len - 2;
                if datalen > 0 {
                    ctx.push(" 0x");
                }
                for i in 0..datalen {
                    if let Some(r) = check(ctx, i + 1) {
                        return Ok(r);
                    }
                    let _ = write!(ctx.out, "{:02x}", buf.u8(cp + i as usize)?);
                }
                datalen
            }
        };
        cp += datalen as usize;
        hlen = hlen.saturating_sub(datalen);
        // 決まった長さと、書かれた長さが違えば知らせる（例: mss なのに長さ 6）
        let expected = datalen + if opt <= 1 { 1 } else { 2 };
        if expected != len {
            let _ = write!(ctx.out, "[len {len}]");
        }
        sep = true;
        if opt == 0 {
            break;
        }
    }
    ctx.push("]");
    Ok(true)
}

// オプションの長さが壊れている（tcpdump の bad:）
fn bad(ctx: &mut Ctx, sep: bool) -> Result<bool, Trunc> {
    ctx.push("[bad opt]");
    if sep {
        ctx.push("]");
    }
    Ok(false)
}
