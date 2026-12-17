// 00-4 Step 3: Rust の既定の表現（repr(Rust)）と repr(C) の大きさの違い。
// repr(Rust) はフィールドの順序を保証せず、コンパイラが並べ替えてよい。
use std::mem::{align_of, offset_of, size_of};

#[allow(dead_code)]
struct Mixed {
    a: u8,
    x: i64,
    b: u8,
}

#[allow(dead_code)]
#[repr(C)]
struct MixedC {
    a: u8,
    x: i64,
    b: u8,
}

fn main() {
    println!(
        "Mixed (repr(Rust)) size={:2} align={}  a@{} x@{} b@{}",
        size_of::<Mixed>(),
        align_of::<Mixed>(),
        offset_of!(Mixed, a),
        offset_of!(Mixed, x),
        offset_of!(Mixed, b)
    );
    println!(
        "MixedC (repr(C))   size={:2} align={}  a@{} x@{} b@{}",
        size_of::<MixedC>(),
        align_of::<MixedC>(),
        offset_of!(MixedC, a),
        offset_of!(MixedC, x),
        offset_of!(MixedC, b)
    );
    // Option<&T> は null を None に使うので、ポインタと同じ 8 バイト（niche 最適化）。
    println!(
        "Option<&u8>={} Option<u64>={} Option<Box<u8>>={}",
        size_of::<Option<&u8>>(),
        size_of::<Option<u64>>(),
        size_of::<Option<Box<u8>>>()
    );
}
