// 読む順番 1/3（全体の順番は docs/mvcc_basics.md の「読む順番」）
//   前に読む: docs/mvcc_basics.md
//   次に読む: src/db.rs
//   このファイルが使う: kvlog::crc32（p30）、std::fs
//   このファイルを使う: src/db.rs
//
// WAL（write-ahead log、先に書くログ）。commit したトランザクション 1 つを、1 レコードにする。
//
//   [crc 4][長さ 4][commit_ts 8][組の数 4][key 長 4][key][val 長 4（0xffffffff は削除）][value] …
//    crc は「長さ」から終わりまで
//
// トランザクションの書き込みは commit まで手元に持つ（ほかから見えない）ので、ログに書くのは commit したものだけ。
// 途中で止まったトランザクションを取り消す（undo）必要はなく、開くときにログを頭から当て直す（redo）だけでよい。
//
// 「commit した」と返してよいのは、このレコードが fsync でディスクまで届いた後（durability。SUBJECT の問い 2）。

use std::fs::{File, OpenOptions};
use std::io::{self, Write};
use std::path::Path;

use kvlog::crc32;

pub const TOMBSTONE: u32 = u32::MAX;

/// commit したトランザクション 1 つ分
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Commit {
    pub ts: u64,
    pub writes: Vec<(Vec<u8>, Option<Vec<u8>>)>,
}

pub fn encode(c: &Commit) -> Vec<u8> {
    let mut body = Vec::new();
    body.extend_from_slice(&c.ts.to_le_bytes());
    body.extend_from_slice(&(c.writes.len() as u32).to_le_bytes());
    for (k, v) in &c.writes {
        body.extend_from_slice(&(k.len() as u32).to_le_bytes());
        body.extend_from_slice(k);
        match v {
            Some(v) => {
                body.extend_from_slice(&(v.len() as u32).to_le_bytes());
                body.extend_from_slice(v);
            }
            None => body.extend_from_slice(&TOMBSTONE.to_le_bytes()),
        }
    }
    let mut rec = Vec::with_capacity(8 + body.len());
    let len = (body.len() as u32).to_le_bytes();
    let crc = crc32::update(crc32::crc32(&len), &body);
    rec.extend_from_slice(&crc.to_le_bytes());
    rec.extend_from_slice(&len);
    rec.extend_from_slice(&body);
    rec
}

fn le32(b: &[u8], off: usize) -> Option<u32> {
    Some(u32::from_le_bytes(b.get(off..off + 4)?.try_into().ok()?))
}

/// buf の先頭の 1 レコードを読む。(Commit, 使ったバイト数)。切れている・壊れていれば None
pub fn decode(buf: &[u8]) -> Option<(Commit, usize)> {
    let crc = le32(buf, 0)?;
    let len = le32(buf, 4)? as usize;
    let body = buf.get(8..8usize.checked_add(len)?)?;
    if crc32::update(crc32::crc32(buf.get(4..8)?), body) != crc {
        return None;
    }
    let ts = u64::from_le_bytes(body.get(0..8)?.try_into().ok()?);
    let n = le32(body, 8)? as usize;
    let mut off = 12;
    let mut writes = Vec::new();
    for _ in 0..n {
        let klen = le32(body, off)? as usize;
        let key = body.get(off + 4..off + 4 + klen)?.to_vec();
        off += 4 + klen;
        let vlen = le32(body, off)?;
        off += 4;
        let value = if vlen == TOMBSTONE {
            None
        } else {
            let v = body.get(off..off + vlen as usize)?.to_vec();
            off += vlen as usize;
            Some(v)
        };
        writes.push((key, value));
    }
    Some((Commit { ts, writes }, 8 + len))
}

pub struct Wal {
    file: File,
    /// ファイルの長さ（書いたところまで）
    len: u64,
    /// 最後に fsync したときの長さ。ここまでは、電源が落ちても残る（fsync が正しく働く限り）
    synced_len: u64,
}

impl Wal {
    /// 開いて、入っている commit を全部返す。末尾の切れた・壊れたレコードは切り捨てる（p30 と同じ）
    pub fn open(path: &Path) -> io::Result<(Wal, Vec<Commit>, u64)> {
        let mut file = OpenOptions::new()
            .read(true)
            .append(true)
            .create(true)
            .open(path)?;
        let data = std::fs::read(path)?;
        let mut commits = Vec::new();
        let mut off = 0;
        while let Some((c, used)) = data.get(off..).and_then(decode) {
            commits.push(c);
            off += used;
        }
        let truncated = (data.len() - off) as u64;
        if truncated > 0 {
            file.set_len(off as u64)?;
            file.sync_all()?;
        }
        file.flush()?;
        let len = off as u64;
        Ok((
            Wal {
                file,
                len,
                synced_len: len,
            },
            commits,
            truncated,
        ))
    }

    /// レコードを末尾に書く。sync なら fdatasync まで待つ
    pub fn append(&mut self, c: &Commit, sync: bool) -> io::Result<()> {
        let rec = encode(c);
        self.file.write_all(&rec)?;
        self.len += rec.len() as u64;
        if sync {
            self.file.sync_data()?;
            self.synced_len = self.len;
        }
        Ok(())
    }

    /// テスト用: 電源が落ちたことにする。fsync していない分（ページキャッシュにしかない分）を、ファイルから消す
    /// 【簡略化】実際の電源の断では、fsync していない分の一部が残ることもある。ここでは最悪の場合（全部消える）にする
    pub fn simulate_power_loss(self) -> io::Result<()> {
        self.file.set_len(self.synced_len)?;
        self.file.sync_all()
    }
}
