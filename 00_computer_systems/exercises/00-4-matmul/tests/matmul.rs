// 3 つの実装が、素朴な定義（ijk）と同じ結果を返すことを確かめる。
// 要素は小さな整数の f64 にする: 積と和がすべて 2^53 未満の整数になり丸めが起きないので、
// 足す順序が違う実装どうしでも == で比べられる（00-2 の非結合性を避けるため）。
use matmul::{Matrix, matmul_blocked, matmul_ijk, matmul_ikj};

fn random(rows: usize, cols: usize, seed: &mut u64) -> Matrix {
    let mut m = Matrix::zeros(rows, cols);
    for v in m.data.iter_mut() {
        *seed ^= *seed << 13;
        *seed ^= *seed >> 7;
        *seed ^= *seed << 17;
        *v = (*seed % 17) as f64 - 8.0;
    }
    m
}

#[test]
fn small_known_values() {
    let a = Matrix::from_rows(&[&[1.0, 2.0], &[3.0, 4.0]]);
    let b = Matrix::from_rows(&[&[5.0, 6.0], &[7.0, 8.0]]);
    let want = Matrix::from_rows(&[&[19.0, 22.0], &[43.0, 50.0]]);
    assert_eq!(matmul_ijk(&a, &b), want);
    assert_eq!(matmul_ikj(&a, &b), want);
    assert_eq!(matmul_blocked(&a, &b, 1), want);
}

#[test]
fn non_square_and_sizes_not_multiple_of_block() {
    let mut seed = 0x9E37_79B9_7F4A_7C15;
    for &(n, k, m) in &[
        (1, 1, 1),
        (3, 5, 2),
        (17, 9, 33),
        (64, 64, 64),
        (70, 31, 45),
    ] {
        let a = random(n, k, &mut seed);
        let b = random(k, m, &mut seed);
        let want = matmul_ijk(&a, &b);
        assert_eq!(matmul_ikj(&a, &b), want, "ikj {n}x{k}x{m}");
        for block in [1, 4, 8, 16, 32, 100] {
            assert_eq!(
                matmul_blocked(&a, &b, block),
                want,
                "blocked({block}) {n}x{k}x{m}"
            );
        }
    }
}

#[test]
#[should_panic(expected = "inner dimensions")]
fn mismatched_dimensions_panic() {
    let a = Matrix::zeros(2, 3);
    let b = Matrix::zeros(2, 3);
    let _ = matmul_ikj(&a, &b);
}
