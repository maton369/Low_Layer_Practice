// 読む順番 6/9
//   前に読む: src/tcp.rs
//   次に読む: src/lib.rs、src/main.rs
//   このファイルが使う: src/bytes.rs
//   このファイルを使う: src/ip.rs（UDP のポート 53）
//
// DNS のメッセージ（RFC 1035）。tcpdump 4.99.6 の print-domain.c の、-v なしの表示に合わせる。
//
//   頭（12 バイト）
//   ┌ id 2 ┬ 印 2 ┬ 問い 2 ┬ 答え 2 ┬ 権威 2 ┬ 追加 2 ┐
//   印: QR(0x8000 返事) opcode(4 ビット) AA(0x0400) TC(0x0200) RD(0x0100) RA(0x0080) Z AD(0x0020) CD(0x0010) rcode(4 ビット)
//   続いて、問い（名前 + 型 2 + クラス 2）、答え・権威・追加（名前 + 型 2 + クラス 2 + TTL 4 + 長さ 2 + 中身）
//
// 名前は、長さ付きのラベルの並びで、0 で終わる: 03 'w' 'w' 'w' 07 'e' 'x' … 00 → "www.example."
// 圧縮: 上位 2 ビットが 11 のバイト（0xc0 以上）は、続く 14 ビットがメッセージの中の番地（そこにある名前の続きを使う）
//   例: c0 0c → 12 番地（問いの名前）を指す
// 番地が自分自身や後ろを指すと、たどるのが終わらない（罠）。tcpdump と同じく、前（より小さい番地）にしか進めない。

use std::fmt::Write as _;
use std::net::Ipv6Addr;

use crate::bytes::{Buf, Trunc};
use crate::print::{Ctx, ipv4_addr};

/// 名前の長さの上限（RFC 1035 の 255 オクテット。tcpdump の MAXCDNAME）
const MAX_NAME: usize = 255;

const OPS: [&str; 16] = [
    "",
    " inv_q",
    " stat",
    " op3",
    " notify",
    " update",
    " op6",
    " op7",
    " op8",
    " updateA",
    " updateD",
    " updateDA",
    " updateM",
    " updateMA",
    " zoneInit",
    " zoneRef",
];

// tcpdump の ns_resp の写し。17 と 21 は先頭に空白がない（元の表のまま。表示を同じにするため）
const RCODES: [&str; 24] = [
    "",
    " FormErr",
    " ServFail",
    " NXDomain",
    " NotImp",
    " Refused",
    " YXDomain",
    " YXRRSet",
    " NXRRSet",
    " NotAuth",
    " NotZone",
    " Resp11",
    " Resp12",
    " Resp13",
    " Resp14",
    " NoChange",
    " BadVers",
    "Resp17",
    " Resp18",
    " Resp19",
    " Resp20",
    "Resp21",
    " Resp22",
    " BadCookie",
];

fn rcode_name(rcode: u16) -> String {
    RCODES
        .get(usize::from(rcode))
        .map_or_else(|| format!(" Resp{}", rcode & 0xfff), |s| s.to_string())
}

fn type_name(t: u16) -> String {
    let name = match t {
        1 => "A",
        2 => "NS",
        5 => "CNAME",
        6 => "SOA",
        12 => "PTR",
        15 => "MX",
        16 => "TXT",
        28 => "AAAA",
        33 => "SRV",
        39 => "DNAME",
        41 => "OPT",
        43 => "DS",
        46 => "RRSIG",
        47 => "NSEC",
        48 => "DNSKEY",
        64 => "SVCB",
        65 => "HTTPS",
        255 => "ANY",
        _ => return format!("Type{t}"),
    };
    name.to_string()
}

fn class_name(c: u16) -> String {
    match c {
        1 => "IN".into(),
        3 => "CHAOS".into(),
        4 => "HS".into(),
        255 => "ANY".into(),
        _ => format!("(Class {c})"),
    }
}

// 例: 問い "38079+ [1au] A? a.example.test. (55)"
//     返事 "38079* 2/0/0 CNAME www.example.test., A 192.0.2.7 (78)"
pub fn print(ctx: &mut Ctx, buf: Buf<'_>, length: u32) -> Result<(), Trunc> {
    ctx.proto = "domain";
    if length < 12 {
        let _ = write!(ctx.out, "domain [length {length} < 12] (invalid)");
        return Ok(());
    }
    buf.bytes(0, 12)?;
    let id = buf.u16(0)?;
    let flags = buf.u16(2)?;
    let (qd, an, ns, ar) = (buf.u16(4)?, buf.u16(6)?, buf.u16(8)?, buf.u16(10)?);
    let opcode = usize::from((flags >> 11) & 0xf);
    let rcode = extended_rcode(buf, flags, qd, an, ns, ar);

    if flags & 0x8000 != 0 {
        // 返事: id、opcode、rcode、AA なら "*"、RA でなければ "-"、TC なら "|"、AD なら "$"
        let _ = write!(
            ctx.out,
            "{id}{}{}{}{}{}{}",
            OPS.get(opcode).unwrap_or(&""),
            rcode_name(rcode),
            if flags & 0x0400 != 0 { "*" } else { "" },
            if flags & 0x0080 != 0 { "" } else { "-" },
            if flags & 0x0200 != 0 { "|" } else { "" },
            if flags & 0x0020 != 0 { "$" } else { "" },
        );
        if qd != 1 {
            let _ = write!(ctx.out, " [{qd}q]");
        }
        // 問いは書かず、飛ばす
        let mut cp = 12usize;
        for _ in 0..qd {
            cp = skip_name(buf, cp).ok_or(Trunc)? + 4;
        }
        let _ = write!(ctx.out, " {an}/{ns}/{ar}");
        // 答えを "," でつないで書く
        let mut left = an;
        if left > 0 {
            cp = record(ctx, buf, cp)?.ok_or(Trunc)?;
            left -= 1;
            while cp < buf.len() && left > 0 {
                ctx.push(",");
                cp = record(ctx, buf, cp)?.ok_or(Trunc)?;
                left -= 1;
            }
        }
        if left > 0 {
            return Err(Trunc);
        }
    } else {
        // 問い: id、opcode、RD なら "+"、CD なら "%"
        let _ = write!(
            ctx.out,
            "{id}{}{}{}",
            OPS.get(opcode).unwrap_or(&""),
            if flags & 0x0100 != 0 { "+" } else { "" },
            if flags & 0x0010 != 0 { "%" } else { "" },
        );
        // 問いには立たないはずの印が立っている
        if flags & 0x6cf != 0 {
            let _ = write!(ctx.out, " [b2&3=0x{flags:x}]");
        }
        if opcode == 1 {
            if qd != 0 {
                let _ = write!(ctx.out, " [{qd}q]");
            }
            if an != 1 {
                let _ = write!(ctx.out, " [{an}a]");
            }
        } else {
            if an != 0 {
                let _ = write!(ctx.out, " [{an}a]");
            }
            if qd != 1 {
                let _ = write!(ctx.out, " [{qd}q]");
            }
        }
        if ns != 0 {
            let _ = write!(ctx.out, " [{ns}n]");
        }
        if ar != 0 {
            let _ = write!(ctx.out, " [{ar}au]");
        }
        let mut cp = 12usize;
        let mut left = qd;
        if left > 0 {
            cp = question(ctx, buf, cp).ok_or(Trunc)?;
            left -= 1;
            while cp < buf.len() && left > 0 {
                cp = question(ctx, buf, cp).ok_or(Trunc)?;
                left -= 1;
            }
        }
        if left > 0 {
            return Err(Trunc);
        }
    }
    let _ = write!(ctx.out, " ({length})");
    Ok(())
}

/// 追加の欄の OPT（EDNS0）にある、rcode の上位 8 ビットを足す（tcpdump と同じく、途中で読めなければ、そこまでの値）
fn extended_rcode(buf: Buf<'_>, flags: u16, qd: u16, an: u16, ns: u16, ar: u16) -> u16 {
    let rcode = flags & 0xf;
    let end = buf.len();
    let mut cp = 12usize;
    for _ in 0..qd {
        let Some(next) = skip_name(buf, cp) else {
            return rcode;
        };
        cp = next + 4;
        if cp >= end {
            return rcode;
        }
    }
    for _ in 0..u32::from(an) + u32::from(ns) {
        let Some(next) = skip_name(buf, cp) else {
            return rcode;
        };
        cp = next + 8;
        let Ok(rdlen) = buf.u16(cp) else { return rcode };
        cp += 2 + usize::from(rdlen);
        if cp >= end {
            return rcode;
        }
    }
    for _ in 0..ar {
        let Some(next) = skip_name(buf, cp) else {
            return rcode;
        };
        cp = next;
        let Ok(typ) = buf.u16(cp) else { return rcode };
        cp += 4;
        let Ok(ext) = buf.u8(cp) else { return rcode };
        if typ == 41 {
            return rcode | (u16::from(ext) << 4);
        }
        cp += 4;
        let Ok(rdlen) = buf.u16(cp) else { return rcode };
        cp += 2 + usize::from(rdlen);
        if cp >= end {
            return rcode;
        }
    }
    rcode
}

/// 名前を飛ばし、その後ろの番地を返す（圧縮のポインターはたどらず、2 バイトで終わり）。壊れていれば None
///   例: 12 番地から 01 'a' 07 'e'… 04 't'… 00 → 名前の後ろ（00 の次）
///       12 番地に c0 0c → 14
pub fn skip_name(buf: Buf<'_>, mut cp: usize) -> Option<usize> {
    let mut i = buf.u8(cp).ok()?;
    cp += 1;
    while i != 0 {
        match i & 0xc0 {
            0xc0 => return Some(cp + 1),
            0x40 => {
                // 拡張ラベル。ビットラベル（0x41）だけ長さが分かる
                if i & 0x3f != 1 {
                    return None;
                }
                let bits = buf.u8(cp).ok()?;
                let bitlen = if bits == 0 { 256 } else { usize::from(bits) };
                cp += 1 + bitlen.div_ceil(8);
            }
            0x80 => return None,
            _ => cp += usize::from(i),
        }
        i = buf.u8(cp).ok()?;
        cp += 1;
    }
    Some(cp)
}

/// 次のラベルの長さ（圧縮なら、そのバイト自身）。読めない・壊れていれば None（壊れていれば印を書く）
fn label_len(ctx: &mut Ctx, buf: Buf<'_>, cp: usize) -> Option<usize> {
    let i = buf.u8(cp).ok()?;
    match i & 0xc0 {
        0x40 => {
            let _ = write!(ctx.out, "<ELT {}>", i & 0x3f);
            None
        }
        0x80 => {
            ctx.push("<BAD LABEL TYPE>");
            None
        }
        _ => Some(usize::from(i)),
    }
}

/// ラベルの文字を書く。ASCII でない文字は "M-"、印字できない文字は "^" を付けて書く（tcpdump の fn_print_char【推測】）。
/// 記録が足りなければ、書けた所までで true（切れた）を返す
fn print_chars(ctx: &mut Ctx, buf: Buf<'_>, cp: usize, n: usize) -> bool {
    for k in 0..n {
        let Ok(mut c) = buf.u8(cp + k) else {
            return true;
        };
        if !c.is_ascii() {
            ctx.push("M-");
            c &= 0x7f;
        }
        if !(0x20..0x7f).contains(&c) {
            ctx.push("^");
            c ^= 0x40;
        }
        ctx.out.push(char::from(c));
    }
    false
}

/// 名前を書き、名前の後ろの番地を返す（圧縮をたどる）。壊れていれば None（"<BAD PTR>" などを書く）
///
///   例: 問いの名前（12 番地）"a.example.test" の後、答えの CNAME の中身 03 'w' 'w' 'w' c0 0e
///   回 | 読んだバイト | すること                         | 書いたもの
///   1  | 03           | ラベル 3 文字                    | "www."
///   2  | c0 0e        | 14 番地へ（14 < 上限なので進める）|
///   3  | 07           | ラベル 7 文字                    | "example."
///   4  | 04           | ラベル 4 文字                    | "test."
///   5  | 00           | 終わり
pub fn print_name(ctx: &mut Ctx, buf: Buf<'_>, mut cp: usize) -> Option<usize> {
    let mut l = label_len(ctx, buf, cp)?;
    let mut max_offset = cp;
    let mut i = buf.u8(cp).ok()?;
    cp += 1;
    let mut compress = false;
    let mut rp = if i & 0xc0 != 0xc0 { cp + l } else { 0 };
    if i == 0 {
        ctx.push(".");
        return Some(rp);
    }
    let mut name_chars = 0usize;
    while i != 0 && cp < buf.len() {
        match i & 0xc0 {
            0xc0 => {
                if !compress {
                    rp = cp + 1;
                    compress = true;
                }
                let low = buf.u8(cp).ok()?;
                let offset = ((usize::from(i) << 8) | usize::from(low)) & 0x3fff;
                // 前にしか進めない（自分や後ろを指すポインターで、たどるのが終わらなくなるのを防ぐ）
                if offset >= max_offset {
                    ctx.push("<BAD PTR>");
                    return None;
                }
                max_offset = offset;
                cp = offset;
                i = buf.u8(cp).ok()?;
                l = label_len(ctx, buf, cp)?;
                cp += 1;
                continue;
            }
            0x40 => {
                let _ = write!(ctx.out, "<ELT {}>", i & 0x3f);
                return None;
            }
            0x80 => {
                ctx.push("<BAD LABEL TYPE>");
                return None;
            }
            _ => {
                if name_chars + l <= MAX_NAME {
                    if print_chars(ctx, buf, cp, l) {
                        return None;
                    }
                } else if name_chars < MAX_NAME && print_chars(ctx, buf, cp, MAX_NAME - name_chars)
                {
                    return None;
                }
                name_chars += l;
            }
        }
        cp += l;
        if name_chars <= MAX_NAME {
            ctx.push(".");
        }
        name_chars += 1;
        i = buf.u8(cp).ok()?;
        l = label_len(ctx, buf, cp)?;
        cp += 1;
        if !compress {
            rp += l + 1;
        }
    }
    if name_chars > MAX_NAME {
        ctx.push("<DOMAIN NAME TOO LONG>");
    }
    Some(rp)
}

/// 問い 1 つ: " A? a.example.test."（クラスが IN でなければ、型の後ろに書く）
fn question(ctx: &mut Ctx, buf: Buf<'_>, start: usize) -> Option<usize> {
    let cp = skip_name(buf, start)?;
    if !buf.has(cp, 4) {
        return None;
    }
    let qtype = buf.u16(cp).ok()?;
    let qclass = buf.u16(cp + 2).ok()?;
    let _ = write!(ctx.out, " {}", type_name(qtype));
    if qclass != 1 {
        let _ = write!(ctx.out, " {}", class_name(qclass));
    }
    ctx.push("? ");
    print_name(ctx, buf, start)?;
    Some(cp + 4)
}

/// 答え 1 つ: " A 192.0.2.7" や " CNAME www.example.test."。次の番地を返す。
/// Ok(None): 壊れている・切れている（呼び出し元が " [|domain]" で終える）
fn record(ctx: &mut Ctx, buf: Buf<'_>, start: usize) -> Result<Option<usize>, Trunc> {
    let Some(mut cp) = skip_name(buf, start) else {
        return Ok(Some(buf.len()));
    };
    if !buf.has(cp, 10) {
        return Ok(Some(buf.len())); // tcpdump も、ここでは何も書かずに、記録の終わりを返す
    }
    let typ = buf.u16(cp)?;
    let class = buf.u16(cp + 2)?;
    cp += 4;
    if class != 1 && typ != 41 {
        let _ = write!(ctx.out, " {}", class_name(class));
    }
    let mut opt_flags = 0u16;
    if typ == 41 {
        opt_flags = buf.u16(cp + 2)?;
    }
    cp += 4; // TTL（OPT では、rcode の上位・版・印）
    let len = usize::from(buf.u16(cp)?);
    cp += 2;
    let _ = write!(ctx.out, " {}", type_name(typ));
    if !buf.has(cp, len) {
        return Ok(None);
    }
    let rp = cp + len;
    match typ {
        1 => {
            let _ = write!(
                ctx.out,
                " {}",
                ipv4_addr(buf.bytes(cp, 4).map_err(|_| Trunc)?)
            );
        }
        28 => {
            let Ok(b) = buf.bytes(cp, 16) else {
                return Ok(None);
            };
            let mut a = [0u8; 16];
            for (d, s) in a.iter_mut().zip(b) {
                *d = *s;
            }
            let _ = write!(ctx.out, " {}", Ipv6Addr::from(a));
        }
        2 | 5 | 12 | 39 => {
            ctx.push(" ");
            if print_name(ctx, buf, cp).is_none() {
                return Ok(None);
            }
        }
        15 => {
            ctx.push(" ");
            if !buf.has(cp, 2) || print_name(ctx, buf, cp + 2).is_none() {
                return Ok(None);
            }
            let _ = write!(ctx.out, " {}", buf.u16(cp)?);
        }
        41 => {
            let _ = write!(ctx.out, " UDPsize={class}");
            if opt_flags & 0x8000 != 0 {
                ctx.push(" DO");
            }
        }
        _ => {} // この課題では、ほかの型の中身は書かない（tcpdump は SOA・TXT・SRV なども書く）
    }
    Ok(Some(rp))
}
