// 01-2 Step 3: キューを Vec の remove(0) で作る場合と、VecDeque（リングバッファ）で作る場合を比べる。
// 長さ len のキューに、push と pop を 1 回ずつ 10 万回繰り返す。
use std::collections::VecDeque;
use std::hint::black_box;
use std::time::Instant;

fn main() {
    const OPS: usize = 100_000;
    for len in [10usize, 1_000, 100_000] {
        let mut v: Vec<u64> = (0..len as u64).collect();
        let t = Instant::now();
        for i in 0..OPS {
            v.push(i as u64);
            black_box(v.remove(0)); // 先頭を取り出すと、残りの len 個を 1 つずつ前にずらす
        }
        let dv = t.elapsed();

        let mut d: VecDeque<u64> = (0..len as u64).collect();
        let t = Instant::now();
        for i in 0..OPS {
            d.push_back(i as u64);
            black_box(d.pop_front()); // head を 1 つ進めるだけ
        }
        let dd = t.elapsed();
        println!(
            "len={len:6}  Vec::remove(0)={:9.1} ns/op  VecDeque::pop_front={:6.1} ns/op",
            dv.as_nanos() as f64 / OPS as f64,
            dd.as_nanos() as f64 / OPS as f64
        );
    }
}
