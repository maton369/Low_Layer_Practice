//! 00-2 §6・§7 を Rust で確かめる: 暗黙の FMA があるか、範囲外の float → int の `as` の結果。
use std::hint::black_box;

#[inline(never)]
fn mul_add(x: f64, y: f64, z: f64) -> f64 {
    x * y + z
}

fn main() {
    let x = black_box(1.0 + 2f64.powi(-30));
    println!("x*x - 1            = {:e}", mul_add(x, x, -1.0));
    println!("x.mul_add(x, -1.0) = {:e}  (明示的な FMA)", x.mul_add(x, -1.0));

    for v in [1e300, -1e300, f64::NAN, 3.99, -3.99] {
        let v = black_box(v);
        println!("{v:>8e} as i64 = {}", v as i64);
    }
    println!("0.1 + 0.2 == 0.3: {}", black_box(0.1) + black_box(0.2) == black_box(0.3));
    println!("NaN == NaN: {}", f64::NAN == black_box(f64::NAN));
    // f64 は Eq / Ord を実装しない（NaN があるため全順序にならない）。sort には total_cmp を使う。
    let mut s = vec![3.0, f64::NAN, 1.0, -0.0, 0.0, 2.0];
    s.sort_by(|a, b| a.total_cmp(b));
    println!("sort_by(total_cmp): {s:?}");
}
