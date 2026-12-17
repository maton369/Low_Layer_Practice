//! 予測 2-2・3-3・6-3 を Rust で確かめる。
//! debug と release で結果が変わることを見るため、run.sh は `cargo run` と `cargo run --release` の両方で実行する。
use std::hint::black_box;
use std::panic;

fn main() {
    // panic しても後続の観測を続けるため catch_unwind で包む。panic メッセージは既定のフックが stderr に出す。

    // 予測 2-2: black_box で値を実行時の値として扱わせる。定数のままだとコンパイル時にエラーになる。
    let x: u8 = black_box(255);
    let r = panic::catch_unwind(|| x + 1);
    println!("[2-2] 255u8 + 1 -> {r:?}");
    println!("      wrapping/checked/saturating: {} / {:?} / {}",
        x.wrapping_add(1), x.checked_add(1), x.saturating_add(1));

    // 予測 3-3
    let big: i32 = black_box(300);
    println!("[3-3] 300i32 as u8 -> {}, u8::try_from(300i32) -> {:?}", big as u8, u8::try_from(big));

    // 予測 6-3: &str の範囲指定はバイト単位。文字の境界でない位置で切ると panic する。
    let s = String::from("日本");
    let end = black_box(2);
    let r = panic::catch_unwind(|| s[0..end].to_string());
    println!("[6-3] Rust &s[0..2] -> {r:?}");
    println!("      len(bytes)={}, chars={}", s.len(), s.chars().count());
}
