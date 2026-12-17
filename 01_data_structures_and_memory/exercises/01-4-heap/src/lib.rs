//! 01-4 Build: 二分ヒープ（最小ヒープ）、ヒープソート、二分探索。設計は `01_data_structures_and_memory/DESIGN.md` の 01-4。
//!
//! ヒープは配列で表す完全二分木。位置 i の子は 2i+1 と 2i+2、親は (i−1)/2。ポインタを持たず、
//! 木の形を添字の計算だけで表すので、連続した領域に収まる（01-2 の連結リストと対照的）。

/// 不変条件（ヒープ条件）: すべての i > 0 で `data[(i - 1) / 2] <= data[i]`。よって最小値は `data[0]`。
pub struct MinHeap<T> {
    data: Vec<T>,
}

impl<T: Ord> MinHeap<T> {
    pub fn new() -> Self {
        MinHeap { data: Vec::new() }
    }

    /// 任意の Vec からヒープを作る。葉でない最後の節から根へ向かって順に下ろす（Floyd の方法）。
    /// 下ろす距離は、木の下の方にある大多数の節では短いので、全体の比較は O(n)（1 つずつ push すると O(n log n)）。
    pub fn from_vec(data: Vec<T>) -> Self {
        let mut h = MinHeap { data };
        let n = h.data.len();
        for i in (0..n / 2).rev() {
            sift_down(&mut h.data, i, n, |a, b| a < b);
        }
        h
    }

    pub fn len(&self) -> usize {
        self.data.len()
    }

    pub fn is_empty(&self) -> bool {
        self.data.is_empty()
    }

    pub fn peek(&self) -> Option<&T> {
        self.data.first()
    }

    /// 末尾に置き、親より小さい間は親と入れ替えて上げる。O(log n)。
    pub fn push(&mut self, x: T) {
        self.data.push(x);
        let mut i = self.data.len() - 1;
        while i > 0 {
            let parent = (i - 1) / 2;
            if self.data[i] >= self.data[parent] {
                break;
            }
            self.data.swap(i, parent);
            i = parent;
        }
    }

    /// 根（最小）を取り出す。末尾の要素を根に移して下ろす。O(log n)。
    pub fn pop(&mut self) -> Option<T> {
        if self.data.is_empty() {
            return None;
        }
        let last = self.data.len() - 1;
        self.data.swap(0, last);
        let min = self.data.pop();
        let n = self.data.len();
        sift_down(&mut self.data, 0, n, |a, b| a < b);
        min
    }
}

impl<T: Ord> Default for MinHeap<T> {
    fn default() -> Self {
        Self::new()
    }
}

/// v[..end] の中で、位置 i の要素を「above(親, 子) が成り立つ」ように下ろす。
/// 子のうち上に来るべき方を 1 回の比較で選び、親と 1 回比べる（1 段あたり最大 2 回の比較）。
fn sift_down<T>(v: &mut [T], mut i: usize, end: usize, above: impl Fn(&T, &T) -> bool) {
    loop {
        let left = 2 * i + 1;
        if left >= end {
            return;
        }
        let right = left + 1;
        let child = if right < end && above(&v[right], &v[left]) {
            right
        } else {
            left
        };
        if !above(&v[child], &v[i]) {
            return;
        }
        v.swap(i, child);
        i = child;
    }
}

/// 昇順に並べる。最大ヒープを作り、根（最大）を末尾と入れ替えて範囲を 1 つ縮めることを繰り返す。
/// 追加のメモリなし、最悪でも O(n log n)。不安定。pdqsort がピボットの失敗を検出したときの逃げ道（Read）。
pub fn heapsort<T: Ord>(v: &mut [T]) {
    let n = v.len();
    for i in (0..n / 2).rev() {
        sift_down(v, i, n, |a, b| a > b);
    }
    for end in (1..n).rev() {
        v.swap(0, end);
        sift_down(v, 0, end, |a, b| a > b);
    }
}

/// 昇順に並んだ v の中で、x 以上の最初の位置を返す（すべて x 未満なら v.len()）。
/// 不変条件: v[..lo] はすべて x 未満、v[hi..] はすべて x 以上。区間 [lo, hi) が空になったら lo が答え。
pub fn lower_bound<T: Ord>(v: &[T], x: &T) -> usize {
    let (mut lo, mut hi) = (0, v.len());
    while lo < hi {
        // (lo + hi) / 2 は、lo + hi が型の上限を超えると折り返す（`01-4_walkthrough.md` §4 の Java の不具合）。
        // usize と Vec の長さでは実際には超えないが、添字が i32 などの言語・型では起きる。
        let mid = lo + (hi - lo) / 2;
        if v[mid] < *x {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    lo
}
