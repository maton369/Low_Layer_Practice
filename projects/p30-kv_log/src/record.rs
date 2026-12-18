// 読む順番 2/5
//   前に読む: src/crc32.rs
//   次に読む: src/store.rs
//   このファイルが使う: src/crc32.rs
//   このファイルを使う: src/store.rs、tests/*.rs
//
// ログの 1 レコードの形（数はリトルエンディアン）
//
//   番地  0        4          8          12           12+k
//         ┌────────┬──────────┬──────────┬────────────┬──────────────┐
//         │ crc 4  │ key 長 4 │ val 長 4 │ key（k）   │ value（v）   │
//         └────────┴──────────┴──────────┴────────────┴──────────────┘
//   crc: 4 番地から終わりまで（長さの欄・key・value）の CRC-32。長さの欄も守る（壊れた長さを信じて読み進めないため）
//   val 長が u32::MAX なら、削除の印（tombstone。value はない）
//
//   例: put("a", "xy") → 15 バイト
//   [crc 4 バイト][01 00 00 00][02 00 00 00][61][78 79]

use crate::crc32;

pub const HEADER: usize = 12;
pub const TOMBSTONE: u32 = u32::MAX;
/// 長さの上限。壊れた長さの欄で、大きすぎるメモリを確保しないため
pub const MAX_KEY: usize = 1 << 16;
pub const MAX_VALUE: usize = 1 << 26;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Record {
    pub key: Vec<u8>,
    /// None なら削除
    pub value: Option<Vec<u8>>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum DecodeError {
    /// 頭か中身の途中でデータが終わった（書いている途中で止まった）
    Incomplete,
    /// CRC が合わない（中身が壊れた、または書いている途中で止まった）
    BadCrc,
    /// 長さの欄が上限を超える（壊れている）
    BadLength,
}

/// レコードをバイトにする。key・value が上限を超えるなら None
pub fn encode(key: &[u8], value: Option<&[u8]>) -> Option<Vec<u8>> {
    if key.len() > MAX_KEY || value.is_some_and(|v| v.len() > MAX_VALUE) {
        return None;
    }
    let vlen = value.map_or(TOMBSTONE, |v| v.len() as u32);
    let mut buf = Vec::with_capacity(HEADER + key.len() + value.map_or(0, <[u8]>::len));
    buf.extend_from_slice(&[0; 4]); // crc は最後に入れる
    buf.extend_from_slice(&(key.len() as u32).to_le_bytes());
    buf.extend_from_slice(&vlen.to_le_bytes());
    buf.extend_from_slice(key);
    if let Some(v) = value {
        buf.extend_from_slice(v);
    }
    let crc = crc32::crc32(buf.get(4..).unwrap_or(&[]));
    buf.splice(0..4, crc.to_le_bytes());
    Some(buf)
}

fn le32(buf: &[u8], off: usize) -> Option<u32> {
    let b: [u8; 4] = buf.get(off..off + 4)?.try_into().ok()?;
    Some(u32::from_le_bytes(b))
}

/// buf の先頭の 1 レコードを読む。成功なら (レコード, 使ったバイト数)
///   例: 15 バイトの put("a","xy") の後に、別のレコードが続く → (Record{a, Some(xy)}, 15)
///       先頭の 14 バイトしかない → Err(Incomplete)
pub fn decode(buf: &[u8]) -> Result<(Record, usize), DecodeError> {
    let (Some(crc), Some(klen), Some(vlen)) = (le32(buf, 0), le32(buf, 4), le32(buf, 8)) else {
        return Err(DecodeError::Incomplete);
    };
    let klen = klen as usize;
    let vbytes = if vlen == TOMBSTONE { 0 } else { vlen as usize };
    if klen > MAX_KEY || vbytes > MAX_VALUE {
        // 長さが壊れているか、途中で切れた頭の後ろに別のデータがある。CRC は、読む範囲が決まらないので確かめられない
        return Err(DecodeError::BadLength);
    }
    let total = HEADER + klen + vbytes;
    let Some(body) = buf.get(4..total) else {
        return Err(DecodeError::Incomplete);
    };
    if crc32::crc32(body) != crc {
        return Err(DecodeError::BadCrc);
    }
    let key = buf
        .get(HEADER..HEADER + klen)
        .ok_or(DecodeError::Incomplete)?
        .to_vec();
    let value = if vlen == TOMBSTONE {
        None
    } else {
        Some(
            buf.get(HEADER + klen..total)
                .ok_or(DecodeError::Incomplete)?
                .to_vec(),
        )
    };
    Ok((Record { key, value }, total))
}
