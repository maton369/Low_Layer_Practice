// AvlMap のテスト。参照実装は std::collections::BTreeMap。
use avl::AvlMap;
use std::collections::BTreeMap;

fn rng(s: &mut u64) -> u64 {
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    *s
}

#[test]
fn insert_get_overwrite() {
    let mut m = AvlMap::new();
    assert!(m.is_empty());
    assert_eq!(m.insert(5, "five"), None);
    assert_eq!(m.insert(3, "three"), None);
    assert_eq!(m.insert(5, "FIVE"), Some("five"));
    assert_eq!(m.len(), 2);
    assert_eq!(m.get(&5), Some(&"FIVE"));
    assert_eq!(m.get(&4), None);
}

#[test]
fn sorted_inserts_stay_balanced() {
    // 平衡化しない二分探索木では、昇順の挿入で高さ = n になる（Investigate）。
    let mut m = AvlMap::new();
    for n in 1..=100_000u64 {
        m.insert(n, ());
        if n.is_power_of_two() {
            m.check_invariants();
            // AVL 木の高さの上限は約 1.44 log2(n + 2)。
            let bound = 1.4405 * ((n + 2) as f64).log2();
            assert!((m.height() as f64) <= bound, "n={n} height={}", m.height());
        }
    }
    assert_eq!(m.height(), 17); // 昇順の挿入では完全二分木に近い形になる（2^17 > 100000）
}

#[test]
fn matches_btreemap_on_random_operations() {
    let mut s = 0x9E37_79B9_7F4A_7C15;
    let mut m = AvlMap::new();
    let mut model = BTreeMap::new();
    for i in 0..200_000 {
        let r = rng(&mut s);
        let k = r % 10_000;
        if r.is_multiple_of(4) {
            assert_eq!(m.get(&k), model.get(&k));
        } else {
            assert_eq!(m.insert(k, r), model.insert(k, r));
        }
        if i % 20_000 == 0 {
            m.check_invariants();
        }
    }
    assert_eq!(m.len(), model.len());
    m.check_invariants();
    // 中順の走査はキーの昇順。
    let got: Vec<_> = m.iter().map(|(k, v)| (*k, *v)).collect();
    let want: Vec<_> = model.iter().map(|(k, v)| (*k, *v)).collect();
    assert_eq!(got, want);
}

#[test]
fn range_matches_btreemap() {
    let mut m = AvlMap::new();
    let mut model = BTreeMap::new();
    let mut s = 3;
    for _ in 0..5_000 {
        let k = rng(&mut s) % 1_000;
        m.insert(k, ());
        model.insert(k, ());
    }
    for (lo, hi) in [(0, 0), (0, 1000), (100, 200), (999, 1000), (500, 400)] {
        let got: Vec<_> = m.range(lo, hi).map(|(k, _)| *k).collect();
        let want: Vec<_> = if lo <= hi {
            model.range(lo..hi).map(|(k, _)| *k).collect()
        } else {
            vec![]
        };
        assert_eq!(got, want, "[{lo}, {hi})");
    }
}
