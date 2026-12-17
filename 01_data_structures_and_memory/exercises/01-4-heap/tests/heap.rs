// MinHeap・heapsort・lower_bound のテスト。参照実装は std の BinaryHeap・sort・partition_point。
use heap::{MinHeap, heapsort, lower_bound};
use std::cell::Cell;
use std::cmp::{Ordering, Reverse};
use std::collections::BinaryHeap;

fn rng(seed: &mut u64) -> u64 {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 7;
    *seed ^= *seed << 17;
    *seed
}

#[test]
fn pops_in_ascending_order() {
    let mut h = MinHeap::new();
    for x in [5, 3, 8, 1, 9, 2, 7] {
        h.push(x);
    }
    assert_eq!(h.peek(), Some(&1));
    let out: Vec<_> = std::iter::from_fn(|| h.pop()).collect();
    assert_eq!(out, vec![1, 2, 3, 5, 7, 8, 9]);
    assert!(h.is_empty());
    assert_eq!(h.pop(), None);
}

#[test]
fn matches_std_binary_heap_on_random_operations() {
    let mut seed = 0x9E37_79B9_7F4A_7C15;
    let mut h = MinHeap::new();
    let mut model = BinaryHeap::new(); // std は最大ヒープなので Reverse で最小ヒープにする
    for _ in 0..100_000 {
        let r = rng(&mut seed);
        if r.is_multiple_of(3) {
            assert_eq!(h.pop(), model.pop().map(|Reverse(x)| x));
        } else {
            let x = r % 1000; // 重複を多くする
            h.push(x);
            model.push(Reverse(x));
        }
        assert_eq!(h.len(), model.len());
        assert_eq!(h.peek(), model.peek().map(|Reverse(x)| x));
    }
}

/// 比較の回数を数える型。
#[derive(Clone)]
struct Counted<'a>(u64, &'a Cell<usize>);
impl PartialEq for Counted<'_> {
    fn eq(&self, o: &Self) -> bool {
        self.0 == o.0
    }
}
impl Eq for Counted<'_> {}
impl PartialOrd for Counted<'_> {
    fn partial_cmp(&self, o: &Self) -> Option<Ordering> {
        Some(self.cmp(o))
    }
}
impl Ord for Counted<'_> {
    fn cmp(&self, o: &Self) -> Ordering {
        self.1.set(self.1.get() + 1);
        self.0.cmp(&o.0)
    }
}

#[test]
fn heapify_is_linear_while_repeated_push_is_n_log_n() {
    let n = 1 << 16;
    let mut seed = 1;
    let data: Vec<u64> = (0..n).map(|_| rng(&mut seed)).collect();

    let c = Cell::new(0);
    let h = MinHeap::from_vec(data.iter().map(|&x| Counted(x, &c)).collect());
    let heapify = c.get();
    assert_eq!(h.len(), n);
    assert!(
        heapify < 2 * n,
        "heapify used {heapify} comparisons for n={n}"
    ); // 下から詰めると O(n)

    let c2 = Cell::new(0);
    let mut h2 = MinHeap::new();
    for &x in &data {
        h2.push(Counted(x, &c2));
    }
    // 1 つずつ push する場合、ランダムな入力では平均 O(1) 回だが、最悪（降順）で log n 回。降順で確かめる。
    let c3 = Cell::new(0);
    let mut h3 = MinHeap::new();
    for x in (0..n as u64).rev() {
        h3.push(Counted(x, &c3));
    }
    assert!(
        c3.get() > 10 * n,
        "descending pushes used {} comparisons",
        c3.get()
    );
    eprintln!(
        "n={n}: from_vec={heapify} ({:.2}n), push(random)={} ({:.2}n), push(descending)={} ({:.2}n)",
        heapify as f64 / n as f64,
        c2.get(),
        c2.get() as f64 / n as f64,
        c3.get(),
        c3.get() as f64 / n as f64
    );
}

#[test]
fn heapsort_matches_std_sort() {
    let mut seed = 42;
    for n in [0, 1, 2, 3, 10, 1000, 50_000] {
        let mut v: Vec<u64> = (0..n).map(|_| rng(&mut seed) % 100).collect();
        let mut want = v.clone();
        want.sort();
        heapsort(&mut v);
        assert_eq!(v, want, "n={n}");
    }
}

#[test]
fn lower_bound_matches_partition_point() {
    let mut seed = 7;
    for n in [0usize, 1, 2, 5, 100, 1000] {
        let mut v: Vec<u64> = (0..n).map(|_| rng(&mut seed) % 50).collect();
        v.sort();
        for x in 0..52 {
            assert_eq!(
                lower_bound(&v, &x),
                v.partition_point(|e| *e < x),
                "n={n} x={x}"
            );
        }
    }
}
