// 00-5 Step 3: C から呼べる Rust の関数。
// #[unsafe(no_mangle)] でシンボル名を mangling せずに出し、extern "C" で C の呼び出し規約に合わせる。

/// p から len バイトの中の、値が b のバイトの個数を返す。
///
/// # Safety
/// p は len バイト読めるか、len == 0 なら null でもよい。
#[unsafe(no_mangle)]
pub unsafe extern "C" fn rl_count_byte(p: *const u8, len: usize, b: u8) -> usize {
    if len == 0 {
        return 0;
    }
    // SAFETY: 呼び出し元が p から len バイト読めることを保証する（上の Safety）。
    let s = unsafe { std::slice::from_raw_parts(p, len) };
    s.iter().filter(|&&x| x == b).count()
}

// mangling される普通の Rust 関数（比較用。C からは名前で呼べない）。
#[inline(never)]
pub fn plain_rust(x: u32) -> u32 {
    x.wrapping_mul(3)
}

#[unsafe(no_mangle)]
pub extern "C" fn rl_plain(x: u32) -> u32 {
    plain_rust(x)
}
