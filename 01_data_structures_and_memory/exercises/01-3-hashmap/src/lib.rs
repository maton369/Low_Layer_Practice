//! 01-3 Build: 開番地法（線形探索）のハッシュ表。設計は `01_data_structures_and_memory/DESIGN.md` の 01-3。
//!
//! 既定のハッシュは標準の `RandomState`（プロセスごとに乱数の鍵を持つ SipHash）。鍵を知らない攻撃者は、
//! 衝突するキーを選べない（`01-3_walkthrough.md` §3 の Investigate）。
use std::collections::hash_map::RandomState;
use std::hash::{BuildHasher, Hash};
use std::mem;

/// 枠に入れる要素。`hash` を保存して、伸ばすときと削除のずらしでハッシュを計算し直さない。
struct Entry<K, V> {
    hash: u64,
    key: K,
    value: V,
}

/// 不変条件:
/// - `slots.len()` は 2 のべき乗で 8 以上、`len * 8 <= slots.len() * 7`（使用率 7/8 以下）
/// - キー k の要素は、`home(k) = hash(k) & mask` から `+1` ずつ進んだ位置にあり、
///   home からその位置までの間に空き枠（`None`）がない（線形探索で必ず見つかる）
pub struct LinearMap<K, V, S = RandomState> {
    slots: Vec<Option<Entry<K, V>>>,
    len: usize,
    hasher: S,
}

const MIN_CAP: usize = 8;

impl<K: Hash + Eq, V> LinearMap<K, V, RandomState> {
    pub fn new() -> Self {
        Self::with_hasher(RandomState::new())
    }
}

impl<K: Hash + Eq, V> Default for LinearMap<K, V, RandomState> {
    fn default() -> Self {
        Self::new()
    }
}

impl<K: Hash + Eq, V, S: BuildHasher> LinearMap<K, V, S> {
    pub fn with_hasher(hasher: S) -> Self {
        LinearMap {
            slots: empty_slots(MIN_CAP),
            len: 0,
            hasher,
        }
    }

    pub fn len(&self) -> usize {
        self.len
    }

    pub fn is_empty(&self) -> bool {
        self.len == 0
    }

    pub fn capacity(&self) -> usize {
        self.slots.len()
    }

    fn mask(&self) -> usize {
        self.slots.len() - 1
    }

    /// 枠 pos にある、ハッシュ値 hash の要素の「home からの距離」。
    fn distance(&self, hash: u64, pos: usize) -> usize {
        pos.wrapping_sub(hash as usize) & self.mask()
    }

    /// キーの位置を返す。空き枠に当たるか、表を 1 周したら None。
    fn find(&self, hash: u64, k: &K) -> Option<usize> {
        let mask = self.mask();
        let mut i = hash as usize & mask;
        for _ in 0..self.slots.len() {
            match &self.slots[i] {
                None => return None,
                Some(e) if e.hash == hash && e.key == *k => return Some(i),
                Some(_) => i = (i + 1) & mask,
            }
        }
        None
    }

    /// 既存のキーなら値を置き換えて古い値を返す。
    pub fn insert(&mut self, k: K, v: V) -> Option<V> {
        let hash = self.hasher.hash_one(&k);
        if let Some(i) = self.find(hash, &k) {
            let e = self.slots[i]
                .as_mut()
                .expect("find returned an occupied slot");
            return Some(mem::replace(&mut e.value, v));
        }
        if (self.len + 1) * 8 > self.slots.len() * 7 {
            self.grow();
        }
        self.place(Entry {
            hash,
            key: k,
            value: v,
        });
        self.len += 1;
        None
    }

    /// 存在しないことが分かっている要素を、home から最初の空き枠に置く。
    fn place(&mut self, e: Entry<K, V>) {
        let mask = self.mask();
        let mut i = e.hash as usize & mask;
        while self.slots[i].is_some() {
            i = (i + 1) & mask;
        }
        self.slots[i] = Some(e);
    }

    /// 容量を 2 倍にし、すべての要素を新しい位置に置き直す（O(n)。償却では 1 回の挿入あたり O(1)）。
    fn grow(&mut self) {
        let new_cap = self.slots.len() * 2;
        let old = mem::replace(&mut self.slots, empty_slots(new_cap));
        for e in old.into_iter().flatten() {
            self.place(e);
        }
    }

    pub fn get(&self, k: &K) -> Option<&V> {
        let hash = self.hasher.hash_one(k);
        self.find(hash, k)
            .and_then(|i| self.slots[i].as_ref())
            .map(|e| &e.value)
    }

    /// 削除して値を返す。空いた枠（穴）の後ろに続く要素を、空き枠に当たるまで順に調べ、
    /// 「home が穴より前（穴をまたいで探索される）」要素を穴に移して、その位置を新しい穴にする
    /// （backward shift deletion。Knuth『The Art of Computer Programming』6.4 の Algorithm R）。
    /// 移さないと、その要素の探索が穴で止まって見つからなくなる。
    /// 墓標（tombstone）を置く方式と違い、削除を繰り返しても探索が長くならない。
    ///
    /// 注意: home にいる要素に当たっても止めてはいけない。その後ろに、穴より前を home とする要素がありうる
    /// （A@0 home0、B@1 home1、C@2 home0 で A を消すと、B は動かないが C は 0 に移す必要がある）。
    pub fn remove(&mut self, k: &K) -> Option<V> {
        let hash = self.hasher.hash_one(k);
        let mut hole = self.find(hash, k)?;
        let removed = self.slots[hole]
            .take()
            .expect("find returned an occupied slot");
        self.len -= 1;
        let mask = self.mask();
        let mut j = hole;
        loop {
            j = (j + 1) & mask;
            let Some(e) = &self.slots[j] else { break };
            // e の home から j までの距離が、穴から j までの距離以上なら、home は穴と同じか穴より前にある。
            if self.distance(e.hash, j) >= j.wrapping_sub(hole) & mask {
                self.slots[hole] = self.slots[j].take();
                hole = j;
            }
        }
        Some(removed.value)
    }

    /// (平均, 最大) の home からの距離。0 なら home の枠にいる。
    pub fn probe_stats(&self) -> (f64, usize) {
        let mut sum = 0usize;
        let mut max = 0usize;
        for (i, e) in self.slots.iter().enumerate() {
            if let Some(e) = e {
                let d = self.distance(e.hash, i);
                sum += d;
                max = max.max(d);
            }
        }
        let avg = if self.len == 0 {
            0.0
        } else {
            sum as f64 / self.len as f64
        };
        (avg, max)
    }
}

fn empty_slots<K, V>(n: usize) -> Vec<Option<Entry<K, V>>> {
    (0..n).map(|_| None).collect()
}
