// p31-btree のテスト（cargo test）。
//   1. ページの形: 節を書いて読むと同じ
//   2. ページのキャッシュ: LRU と Clock が、決まった枠を追い出す。dirty な枠は書き戻す
//   3. 性質のテスト: でたらめな操作の列を、std の BTreeMap と同じに行い、毎回同じ結果か、不変条件が保たれるかを見る
//      （節を小さく（max_keys 4）、キャッシュを小さく（4 枠）して、分割・併合・追い出しを多く起こす）
//   4. 閉じて開き直しても同じ

use std::collections::BTreeMap;
use std::fs;
use std::path::PathBuf;

use btree::page::{self, NONE, Node};
use btree::pool::Pool;
use btree::{BTree, Options, Policy};

fn tempfile(name: &str) -> PathBuf {
    let p = std::env::temp_dir().join(format!("p31-{}-{name}.db", std::process::id()));
    let _ = fs::remove_file(&p);
    p
}

struct Rng(u64);
impl Rng {
    fn next(&mut self) -> u64 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        self.0
    }
    fn below(&mut self, n: u64) -> u64 {
        self.next() % n
    }
}

#[test]
fn page_roundtrip() {
    let nodes = [
        Node::Leaf {
            keys: vec![1, 5, 9],
            values: vec![10, 50, 90],
            next: 7,
        },
        Node::Leaf {
            keys: vec![],
            values: vec![],
            next: NONE,
        },
        Node::Internal {
            keys: vec![20, 40],
            children: vec![3, 4, 5],
        },
        Node::Free { next: 12 },
    ];
    for n in nodes {
        assert_eq!(page::decode(&page::encode(&n)), Some(n));
    }
    let mut bad = page::encode(&Node::Leaf {
        keys: vec![1],
        values: vec![1],
        next: NONE,
    });
    bad[2] = 0xff; // 数を 0xff00 + 1 に壊す（ページに入りきらない）
    bad[3] = 0xff;
    assert_eq!(page::decode(&bad), None);
}

#[test]
fn lru_and_clock_choose_different_victims() {
    // 枠 3。1 2 3 と読み、1 をもう一度読んでから、4 を読む
    //   LRU:   最後に使ったのが一番古いのは 2 → 2 を追い出す → 残り {1, 3, 4}
    //   Clock: 1・2・3 には印がある。針が一周して全部の印を消し、枠 0（ページ 1）を追い出す → 残り {2, 3, 4}
    //          （1 の 2 回目の読みは、もう立っている印を立てるだけで、時刻を持たないので順番を区別できない）
    for (policy, want) in [(Policy::Lru, vec![1, 3, 4]), (Policy::Clock, vec![2, 3, 4])] {
        let path = tempfile(&format!("{policy:?}"));
        let file = fs::OpenOptions::new()
            .read(true)
            .write(true)
            .create(true)
            .truncate(true)
            .open(&path)
            .unwrap();
        let mut pool = Pool::new(file, 3, policy);
        for id in [1, 2, 3, 1, 4] {
            pool.read(id).unwrap();
        }
        assert_eq!(pool.resident(), want, "{policy:?}");
        assert_eq!(
            (pool.stats.fetches, pool.stats.reads),
            (5, 4),
            "1 の 2 回目だけ当たり"
        );
    }
}

#[test]
fn dirty_pages_are_written_back_on_eviction() {
    let path = tempfile("dirty");
    let file = fs::OpenOptions::new()
        .read(true)
        .write(true)
        .create(true)
        .truncate(true)
        .open(&path)
        .unwrap();
    let mut pool = Pool::new(file, 1, Policy::Lru);
    let mut p = [0u8; page::PAGE_SIZE];
    p[0] = 42;
    pool.write(5, &p).unwrap();
    pool.read(6).unwrap(); // 枠 1 つなので、5 を追い出す → 書き戻す
    assert_eq!(pool.stats.writes, 1);
    assert_eq!(
        pool.read(5).unwrap()[0],
        42,
        "追い出した後に読み直しても、書いた値"
    );
}

/// でたらめな操作を n 回。BTreeMap と同じ結果か、不変条件が保たれるか
fn run_random(seed: u64, n: usize, key_space: u64, opts: Options) {
    let path = tempfile(&format!("prop-{seed}-{:?}", opts.policy));
    let mut tree = BTree::open(&path, opts).unwrap();
    let mut model = BTreeMap::new();
    let mut rng = Rng(seed);
    for step in 0..n {
        let key = rng.below(key_space);
        match rng.below(10) {
            0..=4 => {
                let v = rng.next();
                tree.insert(key, v).unwrap();
                model.insert(key, v);
            }
            5..=7 => assert_eq!(
                tree.delete(key).unwrap(),
                model.remove(&key).is_some(),
                "step {step} delete {key}"
            ),
            8 => assert_eq!(
                tree.get(key).unwrap(),
                model.get(&key).copied(),
                "step {step} get {key}"
            ),
            _ => {
                let hi = key + rng.below(50);
                let want: Vec<(u64, u64)> = model.range(key..hi).map(|(k, v)| (*k, *v)).collect();
                assert_eq!(
                    tree.range(key, hi).unwrap(),
                    want,
                    "step {step} range {key}..{hi}"
                );
            }
        }
        if step % 50 == 0 {
            let shape = tree.check().unwrap_or_else(|e| panic!("step {step}: {e}"));
            assert_eq!(shape.keys, model.len(), "step {step}");
        }
    }
    let shape = tree.check().unwrap();
    assert_eq!(shape.keys, model.len());
    // 全部を消すと、葉 1 枚の木に戻り、ほかのページは全部空きの鎖にある
    let keys: Vec<u64> = model.keys().copied().collect();
    for k in keys {
        assert!(tree.delete(k).unwrap());
    }
    let shape = tree.check().unwrap();
    assert_eq!(
        (shape.height, shape.leaves, shape.internal, shape.keys),
        (1, 1, 0, 0)
    );
}

#[test]
fn random_ops_match_btreemap_small_nodes_tiny_cache() {
    for seed in 1..=8 {
        run_random(
            seed,
            4000,
            500,
            Options {
                max_keys: 4,
                pool_pages: 4,
                policy: Policy::Lru,
            },
        );
    }
}

#[test]
fn random_ops_match_btreemap_odd_max_and_clock() {
    for seed in 11..=14 {
        run_random(
            seed,
            4000,
            800,
            Options {
                max_keys: 5,
                pool_pages: 3,
                policy: Policy::Clock,
            },
        );
    }
}

#[test]
fn random_ops_match_btreemap_full_pages() {
    run_random(
        99,
        30000,
        20000,
        Options {
            max_keys: 255,
            pool_pages: 16,
            policy: Policy::Lru,
        },
    );
}

#[test]
fn sequential_insert_and_delete_both_directions() {
    let opts = Options {
        max_keys: 4,
        pool_pages: 8,
        policy: Policy::Lru,
    };
    let path = tempfile("seq");
    let mut t = BTree::open(&path, opts).unwrap();
    for k in 0..1000 {
        t.insert(k, k * 2).unwrap();
    }
    let shape = t.check().unwrap();
    assert!(
        shape.height >= 5,
        "max_keys 4 で 1000 個なら、5 段以上（{shape:?}）"
    );
    assert_eq!(
        t.range(100, 110).unwrap(),
        (100..110).map(|k| (k, k * 2)).collect::<Vec<_>>()
    );
    for k in (0..1000).rev().filter(|k| k % 2 == 0) {
        assert!(t.delete(k).unwrap()); // 大きい方から、偶数を消す
    }
    t.check().unwrap();
    for k in (1..1000).step_by(2) {
        assert!(t.delete(k).unwrap()); // 小さい方から、奇数を消す
    }
    let shape = t.check().unwrap();
    assert_eq!(shape.keys, 0);
}

#[test]
fn reopen_keeps_everything() {
    let opts = Options {
        max_keys: 8,
        pool_pages: 4,
        policy: Policy::Lru,
    };
    let path = tempfile("reopen");
    let mut model = BTreeMap::new();
    {
        let mut t = BTree::open(&path, opts).unwrap();
        let mut rng = Rng(7);
        for _ in 0..3000 {
            let (k, v) = (rng.below(2000), rng.next());
            t.insert(k, v).unwrap();
            model.insert(k, v);
            if rng.below(3) == 0 {
                let d = rng.below(2000);
                t.delete(d).unwrap();
                model.remove(&d);
            }
        }
        t.flush().unwrap();
    }
    // 開き直すときの max_keys は、ファイル（メタ）の値を使う（ここで渡した 200 は使われない）
    let mut t = BTree::open(
        &path,
        Options {
            max_keys: 200,
            ..opts
        },
    )
    .unwrap();
    t.check().unwrap();
    let all = t.range(0, u64::MAX).unwrap();
    assert_eq!(all, model.into_iter().collect::<Vec<_>>());
}
