//! 01-5 Build: AVL 木の順序付きマップ。設計は `01_data_structures_and_memory/DESIGN.md` の 01-5。
//!
//! 二分探索木の各ノードで「左右の部分木の高さの差が 1 以下」を保つ（AVL 条件）。挿入で差が 2 になったら
//! 回転で直す。これで高さは常に約 1.44 log2(n) 以下になり、昇順に挿入しても偏らない（Investigate との対比）。
//! 削除は実装していない（回転の考え方は挿入と同じで、学習の焦点を挿入の平衡化に絞った）。

type Link<K, V> = Option<Box<Node<K, V>>>;

struct Node<K, V> {
    key: K,
    value: V,
    height: usize, // この部分木の高さ（葉は 1）
    left: Link<K, V>,
    right: Link<K, V>,
}

/// 不変条件（`check_invariants` で検査する）:
/// - 二分探索木: 各ノードで、左の部分木のキー < ノードのキー < 右の部分木のキー
/// - `height` = 1 + max(左の高さ, 右の高さ)
/// - AVL 条件: |左の高さ − 右の高さ| <= 1
pub struct AvlMap<K, V> {
    root: Link<K, V>,
    len: usize,
}

fn h<K, V>(n: &Link<K, V>) -> usize {
    n.as_ref().map_or(0, |n| n.height)
}

impl<K, V> Node<K, V> {
    fn update(&mut self) {
        self.height = 1 + h(&self.left).max(h(&self.right));
    }

    /// 右の高さ − 左の高さ。
    fn balance(&self) -> isize {
        h(&self.right) as isize - h(&self.left) as isize
    }
}

/// 右回転: 左の子 l を根に上げる。キーの順序（l.left < l < l.right < n < n.right）は変わらない。
///
/// ```text
///       n            l
///      / \          / \
///     l   C   →    A   n
///    / \              / \
///   A   B            B   C
/// ```
fn rotate_right<K, V>(mut n: Box<Node<K, V>>) -> Box<Node<K, V>> {
    let mut l = n.left.take().expect("rotate_right needs a left child");
    n.left = l.right.take();
    n.update();
    l.right = Some(n);
    l.update();
    l
}

/// 左回転: rotate_right の左右を入れ替えたもの。
fn rotate_left<K, V>(mut n: Box<Node<K, V>>) -> Box<Node<K, V>> {
    let mut r = n.right.take().expect("rotate_left needs a right child");
    n.right = r.left.take();
    n.update();
    r.left = Some(n);
    r.update();
    r
}

/// 子の部分木が変わった後に、n の高さを更新し、AVL 条件が崩れていれば回転で直す。
/// 4 通り: 左左（右回転 1 回）、左右（左の子を左回転してから右回転）、右右、右左。
fn rebalance<K, V>(mut n: Box<Node<K, V>>) -> Box<Node<K, V>> {
    n.update();
    let b = n.balance();
    if b < -1 {
        // 左が 2 高い。左の子が右に傾いていれば、先に左の子を左回転して「左左」の形にする。
        if n.left.as_ref().expect("left is taller").balance() > 0 {
            n.left = n.left.take().map(rotate_left);
        }
        return rotate_right(n);
    }
    if b > 1 {
        if n.right.as_ref().expect("right is taller").balance() < 0 {
            n.right = n.right.take().map(rotate_right);
        }
        return rotate_left(n);
    }
    n
}

/// 部分木 n に (k, v) を入れた新しい部分木を返す。既存のキーなら値を置き換え、古い値を old に入れる。
/// 再帰の深さは木の高さ（O(log n)）なので、スタックは溢れない。
fn insert_node<K: Ord, V>(n: Link<K, V>, k: K, v: V, old: &mut Option<V>) -> Box<Node<K, V>> {
    let Some(mut n) = n else {
        return Box::new(Node {
            key: k,
            value: v,
            height: 1,
            left: None,
            right: None,
        });
    };
    match k.cmp(&n.key) {
        std::cmp::Ordering::Less => n.left = Some(insert_node(n.left.take(), k, v, old)),
        std::cmp::Ordering::Greater => n.right = Some(insert_node(n.right.take(), k, v, old)),
        std::cmp::Ordering::Equal => {
            *old = Some(std::mem::replace(&mut n.value, v));
            return n; // 形が変わらないので平衡化は不要
        }
    }
    rebalance(n)
}

impl<K: Ord, V> AvlMap<K, V> {
    pub fn new() -> Self {
        AvlMap { root: None, len: 0 }
    }

    pub fn len(&self) -> usize {
        self.len
    }

    pub fn is_empty(&self) -> bool {
        self.len == 0
    }

    pub fn height(&self) -> usize {
        h(&self.root)
    }

    pub fn insert(&mut self, k: K, v: V) -> Option<V> {
        let mut old = None;
        self.root = Some(insert_node(self.root.take(), k, v, &mut old));
        if old.is_none() {
            self.len += 1;
        }
        old
    }

    pub fn get(&self, k: &K) -> Option<&V> {
        let mut cur = &self.root;
        while let Some(n) = cur {
            match k.cmp(&n.key) {
                std::cmp::Ordering::Less => cur = &n.left,
                std::cmp::Ordering::Greater => cur = &n.right,
                std::cmp::Ordering::Equal => return Some(&n.value),
            }
        }
        None
    }

    /// キーの昇順（中順の走査）。明示的なスタックを使い、要素ごとに O(1)（償却）。
    pub fn iter(&self) -> impl Iterator<Item = (&K, &V)> {
        let mut stack: Vec<&Node<K, V>> = Vec::new();
        let mut cur = self.root.as_deref();
        std::iter::from_fn(move || {
            while let Some(n) = cur {
                stack.push(n);
                cur = n.left.as_deref();
            }
            let n = stack.pop()?;
            cur = n.right.as_deref();
            Some((&n.key, &n.value))
        })
    }

    /// lo <= key < hi のキーを昇順に返す。範囲の外の部分木には降りない（O(log n + 件数)）。
    pub fn range(&self, lo: K, hi: K) -> impl Iterator<Item = (&K, &V)> {
        fn walk<'a, K: Ord, V>(n: &'a Link<K, V>, lo: &K, hi: &K, out: &mut Vec<(&'a K, &'a V)>) {
            let Some(n) = n else { return };
            if *lo < n.key {
                walk(&n.left, lo, hi, out);
            }
            if *lo <= n.key && n.key < *hi {
                out.push((&n.key, &n.value));
            }
            if n.key < *hi {
                walk(&n.right, lo, hi, out);
            }
        }
        let mut out = Vec::new();
        walk(&self.root, &lo, &hi, &mut out);
        out.into_iter()
    }

    /// 不変条件を検査し、崩れていれば panic する（テスト用）。
    pub fn check_invariants(&self) {
        fn check<K: Ord, V>(n: &Link<K, V>, lo: Option<&K>, hi: Option<&K>) -> (usize, usize) {
            let Some(n) = n else { return (0, 0) };
            assert!(lo.is_none_or(|lo| *lo < n.key), "BST order violated (left)");
            assert!(
                hi.is_none_or(|hi| n.key < *hi),
                "BST order violated (right)"
            );
            let (lh, lc) = check(&n.left, lo, Some(&n.key));
            let (rh, rc) = check(&n.right, Some(&n.key), hi);
            assert_eq!(n.height, 1 + lh.max(rh), "stored height is stale");
            assert!(lh.abs_diff(rh) <= 1, "AVL balance violated: {lh} vs {rh}");
            (n.height, lc + rc + 1)
        }
        let (_, count) = check(&self.root, None, None);
        assert_eq!(count, self.len, "len does not match node count");
    }
}

impl<K: Ord, V> Default for AvlMap<K, V> {
    fn default() -> Self {
        Self::new()
    }
}
