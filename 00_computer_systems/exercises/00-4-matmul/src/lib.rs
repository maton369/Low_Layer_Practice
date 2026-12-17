//! 00-4 Build: 行列積のループの順序とブロック化で、キャッシュの使われ方がどう変わるかを比べる。
//! 設計は `00_computer_systems/DESIGN.md` の 00-4。3 つの実装は同じ積を計算し、
//! 違うのはメモリを読む順序だけ。

/// 行優先（row-major）の密行列。要素 (i, j) は `data[i * cols + j]`。
/// 不変条件: `data.len() == rows * cols`。
#[derive(Debug, Clone, PartialEq)]
pub struct Matrix {
    pub rows: usize,
    pub cols: usize,
    pub data: Vec<f64>,
}

impl Matrix {
    pub fn zeros(rows: usize, cols: usize) -> Self {
        Matrix {
            rows,
            cols,
            data: vec![0.0; rows * cols],
        }
    }

    /// 各行の長さが等しくなければ panic する。
    pub fn from_rows(rows: &[&[f64]]) -> Self {
        let cols = rows.first().map_or(0, |r| r.len());
        assert!(
            rows.iter().all(|r| r.len() == cols),
            "rows have different lengths"
        );
        Matrix {
            rows: rows.len(),
            cols,
            data: rows.concat(),
        }
    }
}

/// 事前条件の検査。a.cols != b.rows なら panic する（積が定義されない）。
fn check(a: &Matrix, b: &Matrix) -> Matrix {
    assert_eq!(
        a.cols, b.rows,
        "inner dimensions differ: {}x{} * {}x{}",
        a.rows, a.cols, b.rows, b.cols
    );
    Matrix::zeros(a.rows, b.cols)
}

/// 定義どおりの順序。最も内側のループで b を列方向に読む（`b[p][j]` の p が動く）ので、
/// b は b.cols * 8 バイトおきの読み込みになり、1 回運んだキャッシュラインを 1 要素しか使わない。
pub fn matmul_ijk(a: &Matrix, b: &Matrix) -> Matrix {
    let mut c = check(a, b);
    let (n, k, m) = (a.rows, a.cols, b.cols);
    for i in 0..n {
        for j in 0..m {
            let mut s = 0.0;
            for p in 0..k {
                s += a.data[i * k + p] * b.data[p * m + j];
            }
            c.data[i * m + j] = s;
        }
    }
    c
}

/// ループの順序を i, p, j に入れ替えた版。最も内側では b の 1 行と c の 1 行を先頭から順に読むので、
/// キャッシュラインの全要素を使い、プリフェッチャも働く（CS:APP 6.6.2 の kij / ikj と同じ考え方）。
/// 足す順序は ijk と同じ（c[i][j] には p = 0, 1, … の順に足される）。
pub fn matmul_ikj(a: &Matrix, b: &Matrix) -> Matrix {
    let mut c = check(a, b);
    let (n, k, m) = (a.rows, a.cols, b.cols);
    for i in 0..n {
        let c_row = &mut c.data[i * m..(i + 1) * m];
        for p in 0..k {
            let aip = a.data[i * k + p];
            let b_row = &b.data[p * m..(p + 1) * m];
            for (cij, bpj) in c_row.iter_mut().zip(b_row) {
                *cij += aip * bpj;
            }
        }
    }
    c
}

/// ikj をブロック（block × block の小行列）単位で行う版。行列がキャッシュに入らない大きさでも、
/// 同じブロックを使い終わるまでキャッシュに残し、DRAM からの読み込みを減らす。
/// ブロックの大きさは「a・b・c の 3 ブロックが L1 か L2 に入る」程度に選ぶ（計測で決める）。
/// p のブロックを外側から順に処理するので、c[i][j] に足す順序は ijk と同じ。
/// 事前条件: block > 0。
pub fn matmul_blocked(a: &Matrix, b: &Matrix, block: usize) -> Matrix {
    assert!(block > 0, "block must be positive");
    let mut c = check(a, b);
    let (n, k, m) = (a.rows, a.cols, b.cols);
    for pp in (0..k).step_by(block) {
        let p_end = (pp + block).min(k);
        for ii in (0..n).step_by(block) {
            let i_end = (ii + block).min(n);
            for jj in (0..m).step_by(block) {
                let j_end = (jj + block).min(m);
                for i in ii..i_end {
                    let c_row = &mut c.data[i * m + jj..i * m + j_end];
                    for p in pp..p_end {
                        let aip = a.data[i * k + p];
                        let b_row = &b.data[p * m + jj..p * m + j_end];
                        for (cij, bpj) in c_row.iter_mut().zip(b_row) {
                            *cij += aip * bpj;
                        }
                    }
                }
            }
        }
    }
    c
}
