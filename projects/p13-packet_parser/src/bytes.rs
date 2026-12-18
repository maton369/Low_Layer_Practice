// 読む順番 1/9（全体の順番は docs/packet_basics.md の「読む順番」）
//   前に読む: docs/packet_basics.md
//   次に読む: src/pcap.rs
//   このファイルを使う: すべてのプロトコルの解析（src/*.rs）
//
// Buf: 記録されたバイト列（の一部）を、範囲を確かめながら読む入れ物。
// パケットは信頼できない入力なので、添字（data[i]）では読まない（範囲外で panic する）。
// 範囲の外を読もうとしたら Err(Trunc) を返し、呼び出し元は「ここで記録が切れた」と表示する（tcpdump の [|tcp] など）。
//
//   例: 記録された 6 バイト [45 00 00 3c 1c 46]
//   u8(0)    → Ok(0x45)
//   u16(2)   → Ok(0x003c)（ネットワークのバイト順 = ビッグエンディアン: 先の番地のバイトが上位）
//   u32(4)   → Err(Trunc)（4・5・6・7 番目が要るが、6 バイトしかない）
//
// 【仕様】TCP/IP のヘッダの数は、ビッグエンディアンで書く（RFC 1700 の「network byte order」）。

/// 記録が切れていて、読みたいバイトがない
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Trunc;

#[derive(Debug, Clone, Copy)]
pub struct Buf<'a> {
    data: &'a [u8],
}

impl<'a> Buf<'a> {
    pub fn new(data: &'a [u8]) -> Self {
        Buf { data }
    }

    /// 記録されているバイト数
    pub fn len(&self) -> usize {
        self.data.len()
    }

    pub fn is_empty(&self) -> bool {
        self.data.is_empty()
    }

    /// off から n バイトが記録されているか
    pub fn has(&self, off: usize, n: usize) -> bool {
        off.checked_add(n).is_some_and(|end| end <= self.data.len())
    }

    pub fn u8(&self, off: usize) -> Result<u8, Trunc> {
        self.data.get(off).copied().ok_or(Trunc)
    }

    pub fn u16(&self, off: usize) -> Result<u16, Trunc> {
        let b = self.bytes(off, 2)?;
        Ok(u16::from_be_bytes([
            b.first().copied().ok_or(Trunc)?,
            b.get(1).copied().ok_or(Trunc)?,
        ]))
    }

    pub fn u32(&self, off: usize) -> Result<u32, Trunc> {
        let b: [u8; 4] = self.bytes(off, 4)?.try_into().map_err(|_| Trunc)?;
        Ok(u32::from_be_bytes(b))
    }

    /// off から n バイト
    pub fn bytes(&self, off: usize, n: usize) -> Result<&'a [u8], Trunc> {
        let end = off.checked_add(n).ok_or(Trunc)?;
        self.data.get(off..end).ok_or(Trunc)
    }

    /// off から後ろ全部（off が終わりより後ろなら空）。下の層のヘッダを飛ばして、上の層に渡すときに使う
    pub fn from(&self, off: usize) -> Buf<'a> {
        Buf {
            data: self.data.get(off..).unwrap_or(&[]),
        }
    }

    /// 先頭から n バイトまでに縮める（n が長さより大きければ、そのまま）。
    /// IP の全体の長さより後ろ（Ethernet の詰め物など）を、上の層に見せないために使う
    pub fn limit(&self, n: usize) -> Buf<'a> {
        Buf {
            data: self.data.get(..n).unwrap_or(self.data),
        }
    }

    pub fn as_slice(&self) -> &'a [u8] {
        self.data
    }
}
