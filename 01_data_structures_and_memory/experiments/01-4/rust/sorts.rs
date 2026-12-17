// 01-4 Step 3: 入力の並び方で、ソートのアルゴリズムの速さがどう変わるかを観測する。
// 素朴なクイックソート（先頭をピボットにする）は、すでに並んだ入力で O(n²) になり、再帰も深くなる。
// 標準ライブラリの sort（安定）と sort_unstable は、並び方を検出して避ける。
use std::hint::black_box;
use std::time::Instant;

fn insertion_sort(v: &mut [u64]) {
    for i in 1..v.len() {
        let mut j = i;
        while j > 0 && v[j - 1] > v[j] {
            v.swap(j - 1, j);
            j -= 1;
        }
    }
}

fn naive_quicksort(v: &mut [u64]) {
    if v.len() <= 1 {
        return;
    }
    let pivot = v[0]; // 先頭をピボットにする（教科書の最も素朴な選び方）
    let mut store = 1;
    for i in 1..v.len() {
        if v[i] < pivot {
            v.swap(i, store);
            store += 1;
        }
    }
    v.swap(0, store - 1);
    let (left, right) = v.split_at_mut(store - 1);
    naive_quicksort(left);
    naive_quicksort(&mut right[1..]);
}

fn input(kind: &str, n: usize) -> Vec<u64> {
    let mut s: u64 = 0x9E37_79B9_7F4A_7C15;
    let mut next = || {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        s
    };
    match kind {
        "random" => (0..n).map(|_| next()).collect(),
        "sorted" => (0..n as u64).collect(),
        "reversed" => (0..n as u64).rev().collect(),
        "few-unique" => (0..n).map(|_| next() % 4).collect(),
        _ => unreachable!(),
    }
}

fn time(name: &str, kind: &str, n: usize, f: impl Fn(&mut [u64])) {
    let mut best = f64::MAX;
    for _ in 0..3 {
        let mut v = input(kind, n);
        let t = Instant::now();
        f(black_box(&mut v));
        best = best.min(t.elapsed().as_secs_f64());
        assert!(v.windows(2).all(|w| w[0] <= w[1]), "{name} {kind} not sorted");
    }
    println!("  {name:16} {kind:10} n={n:7}  {:9.3} ms", best * 1e3);
}

fn main() {
    for kind in ["random", "sorted", "reversed", "few-unique"] {
        time("sort (stable)", kind, 1_000_000, |v| v.sort());
        time("sort_unstable", kind, 1_000_000, |v| v.sort_unstable());
        time("naive quicksort", kind, 20_000, naive_quicksort);
        time("insertion sort", kind, 20_000, insertion_sort);
    }
}
