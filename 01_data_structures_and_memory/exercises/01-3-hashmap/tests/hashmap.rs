// LinearMap のテスト。参照実装は std::collections::HashMap。
use hashmap::LinearMap;
use std::collections::HashMap;
use std::hash::{BuildHasher, Hasher};

#[test]
fn insert_get_overwrite_remove() {
    let mut m = LinearMap::new();
    assert!(m.is_empty());
    assert_eq!(m.insert("a", 1), None);
    assert_eq!(m.insert("b", 2), None);
    assert_eq!(m.insert("a", 3), Some(1)); // 上書きは古い値を返す
    assert_eq!(m.len(), 2);
    assert_eq!(m.get(&"a"), Some(&3));
    assert_eq!(m.get(&"zzz"), None);
    assert_eq!(m.remove(&"a"), Some(3));
    assert_eq!(m.remove(&"a"), None);
    assert_eq!(m.get(&"b"), Some(&2));
    assert_eq!(m.len(), 1);
}

#[test]
fn load_factor_stays_at_most_seven_eighths() {
    let mut m = LinearMap::new();
    for i in 0..10_000u64 {
        m.insert(i, i);
        assert!(
            m.len() * 8 <= m.capacity() * 7,
            "len={} cap={}",
            m.len(),
            m.capacity()
        );
        assert!(m.capacity().is_power_of_two());
    }
}

/// すべてのキーを同じハッシュ値にする（最悪の衝突）。正しさだけはこれでも保たれること。
#[derive(Default, Clone)]
struct Constant;
struct ConstantHasher;
impl Hasher for ConstantHasher {
    fn finish(&self) -> u64 {
        42
    }
    fn write(&mut self, _: &[u8]) {}
}
impl BuildHasher for Constant {
    type Hasher = ConstantHasher;
    fn build_hasher(&self) -> ConstantHasher {
        ConstantHasher
    }
}

fn random_ops<S: BuildHasher>(mut m: LinearMap<u64, u64, S>, ops: usize, key_space: u64) {
    let mut model = HashMap::new();
    let mut seed: u64 = 0x9E37_79B9_7F4A_7C15;
    let mut next = || {
        seed ^= seed << 13;
        seed ^= seed >> 7;
        seed ^= seed << 17;
        seed
    };
    for _ in 0..ops {
        let r = next();
        let k = r % key_space; // 狭いキー空間で、挿入・上書き・削除が同じキーに何度も当たるようにする
        match r % 3 {
            0 => assert_eq!(m.insert(k, r), model.insert(k, r)),
            1 => assert_eq!(m.remove(&k), model.remove(&k)),
            _ => assert_eq!(m.get(&k), model.get(&k)),
        }
        assert_eq!(m.len(), model.len());
    }
    for (k, v) in &model {
        assert_eq!(m.get(k), Some(v));
    }
}

#[test]
fn matches_std_hashmap_on_random_operations() {
    random_ops(LinearMap::new(), 200_000, 5_000);
}

#[test]
fn correct_even_when_every_key_collides() {
    random_ops(LinearMap::with_hasher(Constant), 20_000, 300);
}

#[test]
fn probe_stats_reported() {
    let mut m = LinearMap::new();
    for i in 0..1000u64 {
        m.insert(i, ());
    }
    let (avg, max) = m.probe_stats();
    assert!(avg >= 0.0 && max as f64 >= avg);
    let mut c = LinearMap::with_hasher(Constant);
    for i in 0..100u64 {
        c.insert(i, ());
    }
    let (_, max) = c.probe_stats();
    assert_eq!(max, 99); // 全員が同じ位置を目指すので、最後のキーは 99 枠ずれる
}

/// home を指定できるハッシュ（キーの値をそのままハッシュ値にする）。
#[derive(Default, Clone)]
struct Identity;
struct IdentityHasher(u64);
impl Hasher for IdentityHasher {
    fn finish(&self) -> u64 {
        self.0
    }
    fn write(&mut self, _: &[u8]) {
        unreachable!("only u64 keys are used")
    }
    fn write_u64(&mut self, x: u64) {
        self.0 = x;
    }
}
impl BuildHasher for Identity {
    type Hasher = IdentityHasher;
    fn build_hasher(&self) -> IdentityHasher {
        IdentityHasher(0)
    }
}

#[test]
fn remove_moves_entry_past_one_that_sits_at_its_home() {
    // 容量 8。A=0（home 0, 位置 0）、B=1（home 1, 位置 1）、C=8（home 0, 位置 2）。
    // A を消したとき、B は home にいるので動かないが、C は位置 0 に移さないと見つからなくなる。
    let mut m = LinearMap::with_hasher(Identity);
    m.insert(0u64, 'A');
    m.insert(1u64, 'B');
    m.insert(8u64, 'C');
    assert_eq!(m.remove(&0), Some('A'));
    assert_eq!(m.get(&8), Some(&'C'));
    assert_eq!(m.get(&1), Some(&'B'));
}
