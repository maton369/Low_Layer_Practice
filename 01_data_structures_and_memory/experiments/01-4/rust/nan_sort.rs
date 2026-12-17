// 01-4 Investigate の比較: Rust で同じ並べ替えを書くと何が起きるか。
// f64 は Ord を実装していない（NaN があるため）ので、sort() は書けない。よく見る 2 つの書き方を試す。
use std::cmp::Ordering;

fn main() {
    let mode = std::env::args().nth(1).unwrap_or_default();
    // 2 つ目の引数で要素数を変える（小さい配列では、比較関数の誤りを検出する処理が働かない場合がある）。
    let n: usize = std::env::args().nth(2).and_then(|s| s.parse().ok()).unwrap_or(20);
    let base = [
        72.0, 95.0, 41.0, 88.0, 63.0, 99.0, 15.0, 54.0, 80.0, 33.0, 91.0, 27.0, 68.0, 76.0, 49.0,
        85.0, 12.0, 58.0, 94.0, 37.0,
    ];
    let mut scores: Vec<f64> = (0..n).map(|i| base[i % 20] + (i / 20) as f64 * 0.001).collect();
    scores[7] = f64::NAN;
    match mode.as_str() {
        // partial_cmp は NaN と比べると None。unwrap で panic する。
        "unwrap" => scores.sort_by(|a, b| b.partial_cmp(a).unwrap()),
        // None を Equal として扱う: NaN が「すべてと等しい」ことになり、推移律が崩れる。
        "equal" => scores.sort_by(|a, b| b.partial_cmp(a).unwrap_or(Ordering::Equal)),
        // total_cmp は IEEE 754 の全順序（00-2 で読んだ）。正の NaN は最大。
        _ => scores.sort_by(|a, b| b.total_cmp(a)),
    }
    let rest: Vec<f64> = scores.iter().copied().filter(|x| !x.is_nan()).collect();
    let sorted = rest.windows(2).all(|w| w[0] >= w[1]);
    if n <= 20 {
        println!("{mode:8} n={n} sorted={sorted} {scores:?}");
    } else {
        println!("{mode:8} n={n} sorted={sorted}");
    }
}
