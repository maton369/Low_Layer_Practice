// p13-packet_parser のテスト（cargo test）。tcpdump との出力の比べ合わせは tests/run_tests.sh。
//   1. pcap の頭: バイト順と時刻の精度の 4 通り、壊れたファイル
//   2. 解析の決まり: IPv4 のヘッダの長さ、TCP の相対の番号、DNS の名前の圧縮の罠
//   3. 壊れた入力で panic しない: 記録した pcap を、でたらめに書き換える・途中で切る

use packet_parser::pcap::{self, PcapError};
use packet_parser::{Printer, render};

const FIXTURES: [&[u8]; 7] = [
    include_bytes!("pcaps/tcp4.pcap"),
    include_bytes!("pcaps/tcp6.pcap"),
    include_bytes!("pcaps/dns.pcap"),
    include_bytes!("pcaps/icmp.pcap"),
    include_bytes!("pcaps/arp.pcap"),
    include_bytes!("pcaps/trunc.pcap"),
    include_bytes!("pcaps/craft.pcap"),
];

/// リトルエンディアン・µs の pcap を、ビッグエンディアン・ns に書き直す（同じパケット、同じ時刻）
fn to_big_endian_ns(le: &[u8]) -> Vec<u8> {
    let word =
        |b: &[u8], off: usize| u32::from_le_bytes(b.get(off..off + 4).unwrap().try_into().unwrap());
    let half =
        |b: &[u8], off: usize| u16::from_le_bytes(b.get(off..off + 2).unwrap().try_into().unwrap());
    let mut out = Vec::new();
    out.extend_from_slice(&0xa1b2_3c4du32.to_be_bytes());
    out.extend_from_slice(&half(le, 4).to_be_bytes());
    out.extend_from_slice(&half(le, 6).to_be_bytes());
    for off in [8, 12, 16, 20] {
        out.extend_from_slice(&word(le, off).to_be_bytes());
    }
    let mut pos = 24;
    while pos < le.len() {
        let (sec, usec, caplen, len) = (
            word(le, pos),
            word(le, pos + 4),
            word(le, pos + 8),
            word(le, pos + 12),
        );
        for v in [sec, usec * 1000, caplen, len] {
            out.extend_from_slice(&v.to_be_bytes());
        }
        out.extend_from_slice(le.get(pos + 16..pos + 16 + caplen as usize).unwrap());
        pos += 16 + caplen as usize;
    }
    out
}

#[test]
fn pcap_byte_order_and_precision() {
    let le = FIXTURES[0];
    let (lines_le, err_le) = render(le);
    let (lines_be, err_be) = render(&to_big_endian_ns(le));
    assert!(err_le.is_none() && err_be.is_none());
    assert_eq!(lines_le.len(), 10);
    assert_eq!(
        lines_le, lines_be,
        "ビッグエンディアン・ns でも、同じ行・同じ µs の時刻になる"
    );
}

#[test]
fn pcap_errors() {
    assert_eq!(render(b"short").1, Some(PcapError::TooShort));
    assert!(matches!(render(&[0u8; 24]).1, Some(PcapError::BadMagic(0))));
    // linktype 113（Linux の cooked）は解かない
    let mut cooked = FIXTURES[0].to_vec();
    cooked.splice(20..24, 113u32.to_le_bytes());
    assert_eq!(render(&cooked).1, Some(PcapError::UnsupportedLinkType(113)));
    // パケットの途中でファイルが終わる: 読めた所まで返し、誤りを知らせる
    let file = FIXTURES[0];
    let (lines, err) = render(file.get(..file.len() - 5).unwrap());
    assert_eq!(lines.len(), 9);
    assert_eq!(err, Some(PcapError::TruncatedRecord { index: 10 }));
    // caplen が上限より大きい（後ろを全部パケットとして読ませない）
    // （len も同じだけ大きくする。len より大きい caplen は、別の確かめで弾かれるため）
    let mut big = file.to_vec();
    big.splice(24 + 8..24 + 12, (pcap::MAX_CAPLEN + 1).to_le_bytes());
    big.splice(24 + 12..24 + 16, (pcap::MAX_CAPLEN + 1).to_le_bytes());
    assert!(matches!(
        render(&big).1,
        Some(PcapError::BadRecord { index: 1, .. })
    ));
}

/// Ethernet + IPv4 + TCP のフレームを組む（チェックサムは 0。表示には使わない）
fn frame(ihl: u8, tcp: &[u8]) -> Vec<u8> {
    let mut f = vec![0u8; 12];
    f.extend_from_slice(&[0x08, 0x00]);
    let total = (usize::from(ihl) * 4 + tcp.len()) as u16;
    f.extend_from_slice(&[0x40 | ihl, 0]);
    f.extend_from_slice(&total.to_be_bytes());
    f.extend_from_slice(&[0, 1, 0, 0, 64, 6, 0, 0, 10, 0, 0, 1, 10, 0, 0, 2]);
    f.extend(std::iter::repeat_n(
        1u8,
        usize::from(ihl).saturating_sub(5) * 4,
    )); // オプション（NOP）
    f.extend_from_slice(tcp);
    f
}

fn tcp(sport: u16, dport: u16, seq: u32, ack: u32, flags: u8, payload: &[u8]) -> Vec<u8> {
    let mut t = Vec::new();
    t.extend_from_slice(&sport.to_be_bytes());
    t.extend_from_slice(&dport.to_be_bytes());
    t.extend_from_slice(&seq.to_be_bytes());
    t.extend_from_slice(&ack.to_be_bytes());
    t.extend_from_slice(&[0x50, flags, 0x10, 0x00, 0, 0, 0, 0]);
    t.extend_from_slice(payload);
    t
}

#[test]
fn ipv4_header_length_comes_from_ihl() {
    let seg = tcp(1000, 2000, 7, 0, 0x02, b"");
    for ihl in [5u8, 6, 15] {
        let f = frame(ihl, &seg);
        let line = Printer::new().packet(&f, f.len() as u32);
        assert_eq!(
            line, "IP 10.0.0.1.1000 > 10.0.0.2.2000: Flags [S], seq 7, win 4096, length 0",
            "IHL {ihl}"
        );
    }
    let f = frame(4, &seg);
    assert_eq!(
        Printer::new().packet(&f, f.len() as u32),
        "IP  [header length 16 < 20] (invalid)"
    );
}

#[test]
fn tcp_relative_sequence_numbers() {
    // 手順: SYN（10.0.0.1:1000 → :2000, seq 100）→ SYN+ACK（seq 5000, ack 101）→ データ 3 バイト（seq 101, ack 5001）
    //       → 返事の ACK（seq 5001, ack 104）
    let mut p = Printer::new();
    let mut line = |t: Vec<u8>, reverse: bool| {
        let mut f = frame(5, &t);
        if reverse {
            // 送り元と宛先の IP を入れ替える（14 + 12 から 4 バイトずつ）
            let (a, b) = (
                f.get(26..30).unwrap().to_vec(),
                f.get(30..34).unwrap().to_vec(),
            );
            f.splice(26..30, b);
            f.splice(30..34, a);
        }
        let n = f.len() as u32;
        p.packet(&f, n)
    };
    assert!(line(tcp(1000, 2000, 100, 0, 0x02, b""), false).contains("Flags [S], seq 100, win"));
    assert!(
        line(tcp(2000, 1000, 5000, 101, 0x12, b""), true)
            .contains("Flags [S.], seq 5000, ack 101,")
    );
    assert!(
        line(tcp(1000, 2000, 101, 5001, 0x18, b"abc"), false)
            .contains("Flags [P.], seq 1:4, ack 1,")
    );
    assert!(line(tcp(2000, 1000, 5001, 104, 0x10, b""), true).contains("Flags [.], ack 4,"));
    // 2^32 の一周をまたいでも、差は正しい（4294967295 から 3 バイト → 1:4）
    let mut q = Printer::new();
    let mut f = frame(5, &tcp(1000, 2000, u32::MAX - 1, 0, 0x02, b""));
    q.packet(&f, f.len() as u32);
    f = frame(5, &tcp(2000, 1000, 9, u32::MAX, 0x12, b""));
    let (a, b) = (
        f.get(26..30).unwrap().to_vec(),
        f.get(30..34).unwrap().to_vec(),
    );
    f.splice(26..30, b);
    f.splice(30..34, a);
    q.packet(&f, f.len() as u32);
    let f = frame(5, &tcp(1000, 2000, u32::MAX, 10, 0x18, b"xyz"));
    assert!(q.packet(&f, f.len() as u32).contains("seq 1:4, ack 1,"));
}

#[test]
fn dns_compression_pointer_must_go_backwards() {
    use packet_parser::bytes::Buf;
    use packet_parser::print::Ctx;
    // 12 番地の名前が、12 番地（自分）を指す → <BAD PTR>（たどり続けない）
    let mut msg = vec![0u8; 12];
    msg.extend_from_slice(&[0xc0, 0x0c]);
    let mut ctx = Ctx {
        out: String::new(),
        proto: "domain",
    };
    assert_eq!(
        packet_parser::dns::print_name(&mut ctx, Buf::new(&msg), 12),
        None
    );
    assert_eq!(ctx.out, "<BAD PTR>");
    // 前を指すポインターは、たどる: 12 番地 "a." の後、16 番地が 12 番地を指す
    let mut msg = vec![0u8; 12];
    msg.extend_from_slice(&[1, b'a', 0, 0, 1, b'b', 0xc0, 0x0c]);
    let mut ctx = Ctx {
        out: String::new(),
        proto: "domain",
    };
    assert_eq!(
        packet_parser::dns::print_name(&mut ctx, Buf::new(&msg), 16),
        Some(20)
    );
    assert_eq!(ctx.out, "b.a.");
    // 255 文字を超える名前
    let mut msg = vec![0u8; 12];
    for _ in 0..5 {
        msg.push(63);
        msg.extend(std::iter::repeat_n(b'x', 63));
    }
    msg.push(0);
    let mut ctx = Ctx {
        out: String::new(),
        proto: "domain",
    };
    assert!(packet_parser::dns::print_name(&mut ctx, Buf::new(&msg), 12).is_some());
    assert!(ctx.out.ends_with("<DOMAIN NAME TOO LONG>"));
}

/// 小さな擬似乱数（xorshift。標準ライブラリだけで、再現できる並びを作る）
struct Rng(u64);
impl Rng {
    fn next(&mut self) -> u64 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        self.0
    }
    fn below(&mut self, n: usize) -> usize {
        (self.next() % n as u64) as usize
    }
}

#[test]
fn never_panics_on_mutated_input() {
    // 記録した pcap のパケットの中身を、でたらめに 1〜8 バイト書き換える（pcap の頭は残し、パケットの解析を突く）。
    // panic すれば、このテストが失敗する（overflow-checks で、桁あふれも panic になる）
    let mut rng = Rng(0x9e37_79b9_7f4a_7c15);
    let mut rendered = 0usize;
    for round in 0..20_000 {
        let base = *FIXTURES.get(round % FIXTURES.len()).unwrap();
        let mut file = base.to_vec();
        for _ in 0..1 + rng.below(8) {
            let pos = 24 + 16 + rng.below(file.len() - 40);
            if let Some(b) = file.get_mut(pos) {
                *b = rng.next() as u8;
            }
        }
        rendered += render(&file).0.len();
    }
    assert!(rendered > 0);
}

#[test]
fn never_panics_on_cut_packets() {
    // 1 つのパケットを、先頭の 0〜全部のバイトだけ記録したことにして、全部の長さで解く
    for base in FIXTURES {
        let Ok((_, records)) = pcap::open(base) else {
            panic!()
        };
        for rec in records.flatten() {
            let mut p = Printer::new();
            for cut in 0..=rec.data.len() {
                let line = p.packet(rec.data.get(..cut).unwrap(), rec.len);
                if cut < rec.data.len() && cut < 14 {
                    assert!(line.ends_with("[|ether]"), "{cut}: {line}");
                }
            }
        }
    }
}

#[test]
fn never_panics_on_random_frames() {
    let mut rng = Rng(42);
    let mut p = Printer::new();
    for _ in 0..50_000 {
        let n = rng.below(120);
        let mut f: Vec<u8> = (0..n).map(|_| rng.next() as u8).collect();
        // 3 分の 2 は、IPv4・IPv6 の頭を形だけ正しく作り、上の層（TCP・UDP・ICMP・DNS）まで届かせる。
        // 全体の長さ・proto・ポートは小さい値や境目の値に寄せる（でたらめのままでは、境目にほとんど当たらない）
        if f.len() > 54 && rng.below(3) != 0 {
            let proto = [1u8, 6, 17, 58].get(rng.below(4)).copied().unwrap_or(6);
            let short = (20 + rng.below(40)) as u16;
            if rng.below(2) == 0 {
                f.splice(12..14, [0x08, 0x00]);
                f.splice(14..16, [0x45, 0]);
                f.splice(16..18, short.to_be_bytes());
                f.splice(20..22, [0, 0]);
                f.splice(23..24, [proto]);
                f.splice(36..38, [0, 53]); // 宛先ポート 53（DNS）
            } else {
                f.splice(12..14, [0x86, 0xdd]);
                f.splice(14..15, [0x60]);
                f.splice(18..20, (short - 20).to_be_bytes());
                f.splice(20..21, [proto]);
            }
        }
        let wire = (n + rng.below(100)) as u32;
        let _ = p.packet(&f, wire);
    }
}
