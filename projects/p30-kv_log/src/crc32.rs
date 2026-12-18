// 読む順番 1/5（全体の順番は docs/kv_basics.md の「読む順番」）
//   前に読む: docs/kv_basics.md
//   次に読む: src/record.rs
//   このファイルを使う: src/record.rs
//
// CRC-32（IEEE 802.3、zlib・gzip・PNG と同じもの）。レコードが途中で切れた・壊れたことを見分ける。
//
// 考え方: データを、2 を法とする多項式の係数の並びとみなし、決まった多項式（0x04C11DB7）で割った余りを取る。
// 1 ビットの誤り、連続する 32 ビット以下の誤りは、必ず見つかる【仕様（CRC の性質）】。
// ここでは 1 バイトごとの余りを表（256 個）にしておき、1 バイトずつ進める（表引き型）。
// ビットの並びは「反転した」形（下位ビットから処理する）を使うので、多項式も反転した 0xEDB88320 になる。
//
//   例: crc32(b"123456789") = 0xCBF43926（CRC-32 の確かめの値として広く使われる。tests で確かめる）

// const fn の中では get_mut が使えない書き方になるので、添字を許す（i は 0〜255 で、表の大きさ 256 を超えない）
#[allow(clippy::indexing_slicing)]
const fn make_table() -> [u32; 256] {
    let mut table = [0u32; 256];
    let mut i = 0;
    while i < 256 {
        let mut c = i as u32;
        let mut k = 0;
        // 1 バイト（8 ビット）分、割り算を進める: 最下位ビットが 1 なら、多項式を引く（XOR）
        while k < 8 {
            c = if c & 1 != 0 {
                0xEDB8_8320 ^ (c >> 1)
            } else {
                c >> 1
            };
            k += 1;
        }
        table[i] = c;
        i += 1;
    }
    table
}

/// コンパイルのときに作る表（実行のたびに作らない）
static TABLE: [u32; 256] = make_table();

/// 続きから計算できる形（crc に前の結果を渡す。最初は 0）
///   例: update(update(0, b"1234"), b"56789") == crc32(b"123456789")
pub fn update(crc: u32, data: &[u8]) -> u32 {
    let mut c = !crc;
    for &b in data {
        // 表の添字は (c ^ b) の下位 8 ビット（0〜255）なので、範囲の外にならない
        let idx = ((c ^ u32::from(b)) & 0xff) as usize;
        c = TABLE.get(idx).copied().unwrap_or(0) ^ (c >> 8);
    }
    !c
}

pub fn crc32(data: &[u8]) -> u32 {
    update(0, data)
}
