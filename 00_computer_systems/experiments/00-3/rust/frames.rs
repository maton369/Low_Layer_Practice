// 00-3 Step 3: Rust の extern "C" 関数と、Rust ABI の関数のアセンブリを比べる。
// rustc --crate-type=lib -O --emit asm で出力する。
#![allow(dead_code)]

#[no_mangle]
pub extern "C" fn add3_c(a: i64, b: i64, c: i64) -> i64 {
    a.wrapping_add(b).wrapping_add(c)
}

// Rust ABI は仕様として固定されていない。タプルの返し方はコンパイラの版で変わりうる。
#[inline(never)]
pub fn divmod(a: i64, b: i64) -> (i64, i64) {
    (a / b, a % b)
}

#[no_mangle]
pub extern "C" fn use_divmod(a: i64, b: i64) -> i64 {
    let (q, r) = divmod(a, b);
    q + r
}
