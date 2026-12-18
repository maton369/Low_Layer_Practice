// p30-kv_log のスターター: レコードの形（src/record.rs をこの形から書く）。
// make validate は、この版でテストが失敗することを確かめる。
//
// 書く順番の目安（HINTS.md）:
//   1. encode: [crc 4][key 長 4][val 長 4][key][value]（数はリトルエンディアン、crc は 4 番地から終わりまで）
//   2. decode: 頭の 12 バイトがなければ Incomplete、長さが上限を超えれば BadLength、全体がなければ Incomplete、
//      CRC が合わなければ BadCrc

pub const HEADER: usize = 12;
pub const TOMBSTONE: u32 = u32::MAX;
pub const MAX_KEY: usize = 1 << 16;
pub const MAX_VALUE: usize = 1 << 26;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Record {
    pub key: Vec<u8>,
    pub value: Option<Vec<u8>>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum DecodeError {
    Incomplete,
    BadCrc,
    BadLength,
}

pub fn encode(_key: &[u8], _value: Option<&[u8]>) -> Option<Vec<u8>> {
    None // TODO
}

pub fn decode(_buf: &[u8]) -> Result<(Record, usize), DecodeError> {
    Err(DecodeError::Incomplete) // TODO
}
