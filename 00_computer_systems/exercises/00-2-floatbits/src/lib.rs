//! float64（IEEE 754 binary64）のビット列を分解・組み立てる。
//! 形式・不変条件・代替設計は ../../DESIGN.md の「00-2」を参照。
//!
//! 原理を学ぶため、`to_bits` / `from_bits` 以外の浮動小数点関数は使わない。
//! すべての処理は u64 のビット演算で行うので、結果は CPU の浮動小数点ユニットや丸めモードに依存しない。

const FRACTION_BITS: u32 = 52;
const EXPONENT_BITS: u32 = 11;
const FRACTION_MASK: u64 = (1 << FRACTION_BITS) - 1;
const EXPONENT_MASK: u64 = (1 << EXPONENT_BITS) - 1;
const EXPONENT_MAX: u16 = (1 << EXPONENT_BITS) - 1; // 2047: 無限大と NaN
const BIAS: i32 = 1023;
const SIGN_BIT: u64 = 1 << 63;

/// float64 の 3 つの欄。値の意味は解釈せず、ビット列をそのまま持つ。
/// 不変条件: `biased_exponent < 2^11`、`fraction < 2^52`（`decompose` が作る値は必ず満たす）。
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Parts {
    pub negative: bool,
    /// バイアス 1023 を足した、保存されている生の指数（0〜2047）
    pub biased_exponent: u16,
    /// 仮数の小数部分（hidden bit を含まない 52 ビット）
    pub fraction: u64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Class {
    Zero,
    Subnormal,
    Normal,
    Infinite,
    Nan,
}

/// x を 3 つの欄に分解する。NaN のペイロード（仮数部の中身）も含め、ビット列を失わない。
pub fn decompose(x: f64) -> Parts {
    let bits = x.to_bits();
    Parts {
        negative: bits & SIGN_BIT != 0,
        // as u16: マスク後は 11 ビットに収まるので、切り詰めで値は変わらない
        biased_exponent: ((bits >> FRACTION_BITS) & EXPONENT_MASK) as u16,
        fraction: bits & FRACTION_MASK,
    }
}

/// 3 つの欄から float64 を組み立てる。`decompose` の逆。
/// 事前条件: `Parts` の不変条件を満たすこと。満たさない場合、はみ出したビットはマスクで捨てる（隣の欄を壊さないため）。
pub fn compose(p: Parts) -> f64 {
    let sign = if p.negative { SIGN_BIT } else { 0 };
    let exponent = (u64::from(p.biased_exponent) & EXPONENT_MASK) << FRACTION_BITS;
    f64::from_bits(sign | exponent | (p.fraction & FRACTION_MASK))
}

/// 指数と仮数の組み合わせから種類を判定する（00-2_principles.md §2 の表）。
pub fn classify(p: &Parts) -> Class {
    match (p.biased_exponent, p.fraction) {
        (0, 0) => Class::Zero,
        (0, _) => Class::Subnormal,
        (EXPONENT_MAX, 0) => Class::Infinite,
        (EXPONENT_MAX, _) => Class::Nan,
        _ => Class::Normal,
    }
}

/// 有限の x を `(負か, m, k)` に分解する。|x| = m × 2^k が丸めなしで正確に成り立つ。
/// 正規化数は m が 53 ビット（2^52 ≤ m < 2^53）、非正規化数と 0 は m < 2^52。無限大と NaN は None。
pub fn integer_scaled(x: f64) -> Option<(bool, u64, i32)> {
    let p = decompose(x);
    match classify(&p) {
        Class::Infinite | Class::Nan => None,
        // 非正規化数（と 0）: hidden bit は 0、指数は e = 1 のときと同じ −1022 に固定される。
        // 値 = 0.f × 2^−1022 = f × 2^(−1022 − 52)
        Class::Zero | Class::Subnormal => {
            Some((p.negative, p.fraction, 1 - BIAS - FRACTION_BITS as i32))
        }
        // 正規化数: 値 = 1.f × 2^(e − 1023) = (2^52 + f) × 2^(e − 1023 − 52)
        Class::Normal => Some((
            p.negative,
            (1 << FRACTION_BITS) | p.fraction,
            i32::from(p.biased_exponent) - BIAS - FRACTION_BITS as i32,
        )),
    }
}

/// 値の大小の順序と同じ順序になる整数に写す。
/// 正の数はビット列（符号ビットを除いた 63 ビット）がそのまま大小の順になる（指数が上位にあり、バイアス付きの符号なしで保存されているため）。
/// 負の数はその符号を反転する。+0 と −0 はどちらも 0 になる。
fn ordered(x: f64) -> i64 {
    let bits = x.to_bits();
    // as i64: 符号ビットを落としているので 63 ビットに収まり、正の値のまま変換される
    let magnitude = (bits & !SIGN_BIT) as i64;
    if bits & SIGN_BIT != 0 {
        -magnitude
    } else {
        magnitude
    }
}

/// a と b の間にある float64 の間隔の数（ULP 距離）。隣り合う値なら 1、等しければ 0。
/// NaN を含む場合は None（NaN には順序がない）。±Inf は最大値の次の値として数える。
pub fn ulp_distance(a: f64, b: f64) -> Option<u64> {
    if classify(&decompose(a)) == Class::Nan || classify(&decompose(b)) == Class::Nan {
        return None;
    }
    // 差は −2^63 + 1 〜 2^63 − 1 の 2 倍まで広がりうるので、i128 で計算してからの絶対値を u64 にする。
    // 有限値と Inf の範囲では最大でも 2 × 0x7FF0_0000_0000_0000 < 2^64 なので u64 に収まる。
    let diff = i128::from(ordered(a)) - i128::from(ordered(b));
    Some(diff.unsigned_abs() as u64)
}
