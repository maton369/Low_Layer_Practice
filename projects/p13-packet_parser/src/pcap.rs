// 読む順番 2/9
//   前に読む: src/bytes.rs
//   次に読む: src/print.rs
//   このファイルを使う: src/main.rs、tests/robustness.rs
//
// pcap（libpcap の保存の形式）を読む。
//
//   ファイルの頭（24 バイト）
//   ┌────────┬──────┬──────┬────────┬────────┬─────────┬──────────┐
//   │ magic 4│ 版 2 │ 版 2 │ 時差 4 │ 精度 4 │ snaplen 4│ linktype 4│
//   └────────┴──────┴──────┴────────┴────────┴─────────┴──────────┘
//   パケットごとの頭（16 バイト）+ 記録されたバイト（caplen バイト）
//   ┌────────┬────────────┬──────────┬────────┐
//   │ 秒 4   │ µs か ns 4 │ caplen 4 │ len 4  │  caplen: 記録した長さ、len: 回線の上の本当の長さ（caplen ≤ len）
//   └────────┴────────────┴──────────┴────────┘
//
// pcap の数は、書いた機械のバイト順で書かれる（ネットワークのバイト順ではない）。magic を読んで、どちらの順かを知る:
//   d4 c3 b2 a1 → リトルエンディアンで書いた（µs）    a1 b2 c3 d4 → ビッグエンディアンで書いた（µs）
//   4d 3c b2 a1 → リトルエンディアン（ns）             a1 b2 3c 4d → ビッグエンディアン（ns）

use std::fmt;

/// 1 つのパケットの記録の上限。これより大きい caplen は、壊れたファイルとみなす
/// （libpcap も同じように上限を持つ【推測（MAXIMUM_SNAPLEN 262144 と読んだが、sf-pcap.c は読んでいない）】）
pub const MAX_CAPLEN: u32 = 262_144;

/// Ethernet（LINKTYPE_ETHERNET）
pub const LINKTYPE_ETHERNET: u32 = 1;

#[derive(Debug, PartialEq, Eq)]
pub enum PcapError {
    TooShort,
    BadMagic(u32),
    UnsupportedLinkType(u32),
    /// パケットの頭か中身の途中で、ファイルが終わった
    TruncatedRecord {
        index: usize,
    },
    /// caplen が大きすぎる、または len より大きい、または両方 0
    BadRecord {
        index: usize,
        caplen: u32,
        len: u32,
    },
}

impl fmt::Display for PcapError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            PcapError::TooShort => write!(f, "file too short for pcap header"),
            PcapError::BadMagic(m) => write!(f, "bad magic number 0x{m:08x} (not a pcap file)"),
            PcapError::UnsupportedLinkType(t) => write!(f, "unsupported link type {t}"),
            PcapError::TruncatedRecord { index } => {
                write!(f, "packet {index}: truncated dump file")
            }
            PcapError::BadRecord { index, caplen, len } => {
                write!(
                    f,
                    "packet {index}: invalid header: caplen={caplen}, len={len}"
                )
            }
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Header {
    pub big_endian: bool,
    pub nanosecond: bool,
    pub snaplen: u32,
    pub linktype: u32,
}

#[derive(Debug, Clone, Copy)]
pub struct Record<'a> {
    pub sec: u32,
    /// 秒の下の µs（ns のファイルなら、1000 で割ってそろえる）
    pub usec: u32,
    /// 回線の上の長さ
    pub len: u32,
    /// 記録されたバイト（caplen バイト）
    pub data: &'a [u8],
}

/// ファイルの頭を読み、パケットを 1 つずつ返す読み手を作る
///   例: d4 c3 b2 a1 02 00 04 00 … 01 00 00 00 → リトルエンディアン、µs、Ethernet
pub fn open(file: &[u8]) -> Result<(Header, Records<'_>), PcapError> {
    let head: [u8; 24] = file
        .get(..24)
        .ok_or(PcapError::TooShort)?
        .try_into()
        .map_err(|_| PcapError::TooShort)?;
    let magic_le = u32::from_le_bytes(word(&head, 0));
    let (big_endian, nanosecond) = match magic_le {
        0xa1b2_c3d4 => (false, false),
        0xa1b2_3c4d => (false, true),
        0xd4c3_b2a1 => (true, false),
        0x4d3c_b2a1 => (true, true),
        other => return Err(PcapError::BadMagic(other)),
    };
    let read = |off: usize| {
        if big_endian {
            u32::from_be_bytes(word(&head, off))
        } else {
            u32::from_le_bytes(word(&head, off))
        }
    };
    // linktype の上位 16 ビットは FCS などの印に使われる。下位 16 ビットが種類
    let linktype = read(20) & 0xffff;
    if linktype != LINKTYPE_ETHERNET {
        return Err(PcapError::UnsupportedLinkType(linktype));
    }
    let header = Header {
        big_endian,
        nanosecond,
        snaplen: read(16),
        linktype,
    };
    Ok((
        header,
        Records {
            file,
            pos: 24,
            header,
            index: 0,
            done: false,
        },
    ))
}

// head の off から 4 バイト（head は 24 バイトで、off は 0・16・20 だけなので、いつも足りる）
fn word(head: &[u8; 24], off: usize) -> [u8; 4] {
    let mut w = [0u8; 4];
    for (i, b) in w.iter_mut().enumerate() {
        *b = head.get(off + i).copied().unwrap_or(0);
    }
    w
}

pub struct Records<'a> {
    file: &'a [u8],
    pos: usize,
    header: Header,
    index: usize,
    done: bool,
}

impl<'a> Iterator for Records<'a> {
    type Item = Result<Record<'a>, PcapError>;

    // 例: pos 24、頭 [秒 0x65…][µs 1000][caplen 74][len 74] → 記録 24+16 .. 24+16+74、pos は 114 へ
    fn next(&mut self) -> Option<Self::Item> {
        if self.done || self.pos == self.file.len() {
            return None;
        }
        let index = self.index + 1;
        self.index = index;
        let Some(head) = self.file.get(self.pos..).and_then(|rest| rest.get(..16)) else {
            self.done = true;
            return Some(Err(PcapError::TruncatedRecord { index }));
        };
        let read = |off: usize| {
            let mut w = [0u8; 4];
            for (i, b) in w.iter_mut().enumerate() {
                *b = head.get(off + i).copied().unwrap_or(0);
            }
            if self.header.big_endian {
                u32::from_be_bytes(w)
            } else {
                u32::from_le_bytes(w)
            }
        };
        let (sec, frac, caplen, len) = (read(0), read(4), read(8), read(12));
        // 壊れた頭: caplen が上限より大きい（後ろを全部パケットとして読んでしまう）、len より大きい、両方 0
        if caplen > MAX_CAPLEN || caplen > len || (caplen == 0 && len == 0) {
            self.done = true;
            return Some(Err(PcapError::BadRecord { index, caplen, len }));
        }
        let start = self.pos + 16;
        let Some(data) = self
            .file
            .get(start..)
            .and_then(|rest| rest.get(..caplen as usize))
        else {
            self.done = true;
            return Some(Err(PcapError::TruncatedRecord { index }));
        };
        self.pos = start + caplen as usize;
        let usec = if self.header.nanosecond {
            frac / 1000
        } else {
            frac
        };
        Some(Ok(Record {
            sec,
            usec,
            len,
            data,
        }))
    }
}
