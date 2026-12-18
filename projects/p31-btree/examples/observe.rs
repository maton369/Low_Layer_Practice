// docs/btree_basics.md の観測。実行: cargo run --release --example observe（examples/run_observe.sh から）
//   1. 埋まり方: 順番に入れる・でたらめに入れる
//   2. 範囲検索: 葉の鎖をたどる・キーごとに root から下りる
//   3. キャッシュの大きさと、ディスクから読んだ回数（LRU・Clock）
//   4. よく読むページと、全部をなめる検索（スキャン）が混ざるとき

use std::path::PathBuf;

use btree::{BTree, Options, Policy};

struct Rng(u64);
impl Rng {
    fn next(&mut self) -> u64 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        self.0
    }
}

fn path(name: &str) -> PathBuf {
    let p = std::env::temp_dir().join(format!("p31-observe-{}-{name}.db", std::process::id()));
    let _ = std::fs::remove_file(&p);
    p
}

const N: u64 = 100_000;

/// N 個のでたらめなキー（0〜2^40）の木を作り、キーの一覧も返す
fn build(name: &str, opts: Options) -> (BTree, Vec<u64>) {
    let mut t = BTree::open(path(name), opts).unwrap();
    let mut rng = Rng(12345);
    let mut keys = Vec::new();
    for _ in 0..N {
        let k = rng.next() >> 24;
        t.insert(k, k).unwrap();
        keys.push(k);
    }
    keys.sort_unstable();
    keys.dedup();
    (t, keys)
}

fn main() {
    let big = Options {
        pool_pages: 4096,
        ..Options::default()
    }; // 全部が載る大きさ（1・2 では、ディスクの読みを数えない）

    println!("===== 1. 埋まり方（max_keys 255、{N} 個）");
    for (name, sequential) in [("順番に入れる", true), ("でたらめに入れる", false)] {
        let mut t = BTree::open(path(name), big).unwrap();
        let mut rng = Rng(1);
        for i in 0..N {
            let k = if sequential { i } else { rng.next() };
            t.insert(k, k).unwrap();
        }
        let s = t.check().unwrap();
        println!(
            "{name}: 高さ {}、葉 {}、内部 {}、葉の平均の埋まり {:.1}%",
            s.height,
            s.leaves,
            s.internal,
            100.0 * s.keys as f64 / (s.leaves as f64 * 255.0)
        );
    }

    println!("===== 2. 範囲検索（{N} 個の木で、連続する 10000 個のキー）");
    let (mut t, keys) = build("range", big);
    let (lo, hi) = (keys[40_000], keys[50_000]);
    t.reset_stats();
    let got = t.range(lo, hi).unwrap();
    let by_chain = t.stats().fetches;
    t.reset_stats();
    for &k in &keys[40_000..50_000] {
        t.get(k).unwrap();
    }
    let by_get = t.stats().fetches;
    println!(
        "葉の鎖をたどる: {} 個を {} ページの読みで",
        got.len(),
        by_chain
    );
    println!(
        "キーごとに root から下りる: {} ページの読み（高さ {} × 10000）",
        by_get,
        t.check().unwrap().height
    );

    println!("===== 3. キャッシュの大きさと、ディスクから読んだ回数（でたらめな get 50000 回）");
    let (mut t0, _) = build("size", big);
    let s = t0.check().unwrap();
    t0.flush().unwrap();
    println!("（木のページの数: 葉 {} + 内部 {}）", s.leaves, s.internal);
    for policy in [Policy::Lru, Policy::Clock] {
        for pages in [8, 32, 128, 512] {
            let opts = Options {
                pool_pages: pages,
                policy,
                ..Options::default()
            };
            let mut t = BTree::open(
                std::env::temp_dir().join(format!("p31-observe-{}-size.db", std::process::id())),
                opts,
            )
            .unwrap();
            let mut rng = Rng(777);
            let ks: Vec<u64> = keys.clone();
            t.reset_stats();
            for _ in 0..50_000 {
                let k = ks[(rng.next() % ks.len() as u64) as usize];
                t.get(k).unwrap();
            }
            let st = t.stats();
            println!(
                "{policy:?} 枠 {pages:>3}: 読み {:>6}、ディスクから {:>6}（当たり {:.1}%）",
                st.fetches,
                st.reads,
                100.0 * (1.0 - st.reads as f64 / st.fetches as f64)
            );
        }
    }

    println!(
        "===== 4. よく読むキーの get と、全部をなめる検索（スキャン）を交互に（枠 96、20 回）"
    );
    // よく読むキー: 40 か所から 25 個ずつ続けて取る（1 か所は 1〜2 枚の葉に入る → 合わせて 40〜80 枚。枠 96 に載る）
    let hot: Vec<u64> = (0..40)
        .flat_map(|j| keys[j * 2400..j * 2400 + 25].to_vec())
        .collect();
    for policy in [Policy::Lru, Policy::Clock] {
        for scan in [false, true] {
            let opts = Options {
                pool_pages: 96,
                policy,
                ..Options::default()
            };
            let mut t = BTree::open(
                std::env::temp_dir().join(format!("p31-observe-{}-size.db", std::process::id())),
                opts,
            )
            .unwrap();
            for &k in &hot {
                t.get(k).unwrap(); // 一度読んで、キャッシュに載せる
            }
            let mut reads = 0;
            for _ in 0..20 {
                if scan {
                    t.range(0, u64::MAX).unwrap(); // 全部の葉（約 540 枚）をなめる
                }
                t.reset_stats();
                for &k in &hot {
                    t.get(k).unwrap();
                }
                reads += t.stats().reads;
            }
            let label = if scan {
                "スキャンあり"
            } else {
                "スキャンなし"
            };
            println!(
                "{policy:?} {label}: よく読むキーの get 1 周（{} 個）あたり、ディスクから {:.1} ページ",
                hot.len(),
                reads as f64 / 20.0
            );
        }
    }
}
