// 読む順番 3/4
//   前に読む: src/pool.rs
//   次に読む: src/lib.rs、tests/prop.rs
//   このファイルが使う: src/page.rs（節の形）、src/pool.rs（ページの読み書き）
//   このファイルを使う: tests/prop.rs、examples/observe.rs
//
// ディスク上の B+ 木（キー u64 → 値 u64）。
//
//   ページ 0: メタ（root の番号、ページの数、空きページの鎖の先頭、max_keys）
//
//                     [内部 30 | 60]                        ← root
//            ┌──────────────┼──────────────┐
//     [内部 10 | 20]   [内部 40 | 50]   [内部 70]
//     ┌───┼────┐        …                …
//   [葉 1 5][葉 10 15][葉 20 25] ─next→ [葉 30 …] ─next→ … ─next→ NONE
//
// 決まり（不変条件。check で確かめる）:
//   1. 全部の葉は、root から同じ深さにある
//   2. root 以外の節は、max_keys / 2 以上、max_keys 以下のキーを持つ（半分は埋まっている）
//   3. 内部の節の keys[i]: children[i] の下のキーは全部 keys[i] 未満、children[i+1] の下のキーは全部 keys[i] 以上
//   4. 葉を next でたどると、全部のキーが小さい順に 1 回ずつ現れる
//   5. 使っているページと、空きの鎖のページを合わせると、メタ以外の全部のページになる（ページを失わない）
//
// 各操作は、ページを pool から写しで読み、節に直し（decode）、変えたら節をページに直して（encode）pool に書く。

use std::fs::OpenOptions;
use std::io;
use std::path::Path;

use crate::page::{self, MAX_KEYS_LIMIT, Meta, NONE, Node, PageId};
use crate::pool::{Policy, Pool, Stats};

#[derive(Debug, Clone, Copy)]
pub struct Options {
    /// 1 つの節のキーの上限（4 以上、255 以下）
    pub max_keys: usize,
    /// ページのキャッシュの枠の数
    pub pool_pages: usize,
    pub policy: Policy,
}

impl Default for Options {
    fn default() -> Self {
        Options {
            max_keys: MAX_KEYS_LIMIT,
            pool_pages: 64,
            policy: Policy::Lru,
        }
    }
}

pub struct BTree {
    pool: Pool,
    meta: Meta,
    max_keys: usize,
}

fn corrupt(what: &str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, what.to_string())
}

/// 葉と内部の節の、keys の中で key をどこに置くか・どの子へ下りるか（upper bound: key 以下のキーの数）
///   例: keys [20, 40]。key 5 → 0、key 20 → 1（20 は children[1] の側）、key 45 → 2
fn child_index(keys: &[u64], key: u64) -> usize {
    keys.partition_point(|&k| k <= key)
}

/// 分割の結果: 新しい右の節の番号と、親に入れる仕切りのキー
type Split = Option<(u64, PageId)>;

impl BTree {
    /// path を開く（なければ作る）。max_keys は、作るときだけ使う（開くときはメタの値）
    pub fn open(path: impl AsRef<Path>, opts: Options) -> io::Result<BTree> {
        let file = OpenOptions::new()
            .read(true)
            .write(true)
            .create(true)
            .truncate(false)
            .open(path)?;
        let empty = file.metadata()?.len() == 0;
        let mut pool = Pool::new(file, opts.pool_pages, opts.policy);
        if empty {
            let max_keys = opts.max_keys.clamp(4, MAX_KEYS_LIMIT);
            // 新しい木: ページ 0 がメタ、ページ 1 が空の葉（root）
            let meta = Meta {
                root: 1,
                page_count: 2,
                free_head: NONE,
                max_keys: max_keys as u32,
            };
            pool.write(0, &page::encode_meta(&meta))?;
            pool.write(
                1,
                &page::encode(&Node::Leaf {
                    keys: vec![],
                    values: vec![],
                    next: NONE,
                }),
            )?;
            return Ok(BTree {
                pool,
                meta,
                max_keys,
            });
        }
        let meta = page::decode_meta(&pool.read(0)?).ok_or_else(|| corrupt("bad meta page"))?;
        Ok(BTree {
            pool,
            meta,
            max_keys: meta.max_keys as usize,
        })
    }

    fn load(&mut self, id: PageId) -> io::Result<Node> {
        page::decode(&self.pool.read(id)?).ok_or_else(|| corrupt("bad page"))
    }

    fn store(&mut self, id: PageId, node: &Node) -> io::Result<()> {
        self.pool.write(id, &page::encode(node))
    }

    fn save_meta(&mut self) -> io::Result<()> {
        let m = page::encode_meta(&self.meta);
        self.pool.write(0, &m)
    }

    /// 新しいページを用意する（空きの鎖があれば、その先頭を使い直す。なければファイルの末尾を伸ばす）
    fn allocate(&mut self) -> io::Result<PageId> {
        if self.meta.free_head != NONE {
            let id = self.meta.free_head;
            match self.load(id)? {
                Node::Free { next } => self.meta.free_head = next,
                _ => return Err(corrupt("free list points to a used page")),
            }
            return Ok(id);
        }
        let id = self.meta.page_count;
        self.meta.page_count += 1;
        Ok(id)
    }

    /// 使わなくなったページを、空きの鎖の先頭につなぐ
    fn free(&mut self, id: PageId) -> io::Result<()> {
        let next = self.meta.free_head;
        self.store(id, &Node::Free { next })?;
        self.meta.free_head = id;
        Ok(())
    }

    pub fn stats(&self) -> Stats {
        self.pool.stats
    }

    pub fn reset_stats(&mut self) {
        self.pool.stats = Stats::default();
    }

    /// dirty なページとメタをディスクに書く
    pub fn flush(&mut self) -> io::Result<()> {
        self.save_meta()?;
        self.pool.flush()
    }

    pub fn resident_pages(&self) -> Vec<PageId> {
        self.pool.resident()
    }

    // ------------------------------------------------------------------ 探す

    /// 例（上の図）: get(25) → root [30|60] で 25 < 30 → children[0] → [10|20] で 20 ≤ 25 → children[2]
    ///               → 葉 [20 25] → 25 の値。読むページは、木の高さの数（ここでは 3）
    pub fn get(&mut self, key: u64) -> io::Result<Option<u64>> {
        let mut id = self.meta.root;
        loop {
            match self.load(id)? {
                Node::Internal { keys, children } => {
                    id = *children
                        .get(child_index(&keys, key))
                        .ok_or_else(|| corrupt("child"))?;
                }
                Node::Leaf { keys, values, .. } => {
                    return Ok(keys
                        .binary_search(&key)
                        .ok()
                        .and_then(|i| values.get(i).copied()));
                }
                Node::Free { .. } => return Err(corrupt("reached a free page")),
            }
        }
    }

    /// lo 以上 hi 未満の組を、キーの順に返す。lo のある葉まで 1 回だけ下り、あとは葉の next をたどる
    /// （キーごとに root から下りると、キー 1 つに高さの数のページを読む。葉をたどれば、葉 1 枚に 1 回）
    pub fn range(&mut self, lo: u64, hi: u64) -> io::Result<Vec<(u64, u64)>> {
        let mut out = Vec::new();
        let mut id = self.meta.root;
        loop {
            match self.load(id)? {
                Node::Internal { keys, children } => {
                    id = *children
                        .get(child_index(&keys, lo))
                        .ok_or_else(|| corrupt("child"))?;
                }
                Node::Leaf { .. } => break,
                Node::Free { .. } => return Err(corrupt("reached a free page")),
            }
        }
        while id != NONE {
            let Node::Leaf { keys, values, next } = self.load(id)? else {
                return Err(corrupt("leaf chain"));
            };
            for (k, v) in keys.into_iter().zip(values) {
                if k >= hi {
                    return Ok(out);
                }
                if k >= lo {
                    out.push((k, v));
                }
            }
            id = next;
        }
        Ok(out)
    }

    // ------------------------------------------------------------------ 入れる

    /// key に value を入れる（あれば置き換える）。
    pub fn insert(&mut self, key: u64, value: u64) -> io::Result<()> {
        let root = self.meta.root;
        if let Some((sep, right)) = self.insert_into(root, key, value)? {
            // root が分かれた: 新しい root を作り、木が 1 段高くなる（B+ 木は、上に伸びる）
            //   例: root [葉 1 2 3 4 5] が [1 2] と [3 4 5] に分かれた → 新しい root [内部 3]、children [左, 右]
            let new_root = self.allocate()?;
            self.store(
                new_root,
                &Node::Internal {
                    keys: vec![sep],
                    children: vec![root, right],
                },
            )?;
            self.meta.root = new_root;
        }
        self.save_meta()
    }

    /// id の節の下に入れる。id の節が分かれたら、(親に入れる仕切り, 右の節) を返す
    fn insert_into(&mut self, id: PageId, key: u64, value: u64) -> io::Result<Split> {
        match self.load(id)? {
            Node::Leaf {
                mut keys,
                mut values,
                next,
            } => {
                match keys.binary_search(&key) {
                    Ok(i) => {
                        if let Some(v) = values.get_mut(i) {
                            *v = value;
                        }
                    }
                    Err(i) => {
                        keys.insert(i, key);
                        values.insert(i, value);
                    }
                }
                if keys.len() <= self.max_keys {
                    self.store(id, &Node::Leaf { keys, values, next })?;
                    return Ok(None);
                }
                // 葉の分割（max_keys 4、キー 5 つになった）:
                //   前 [1 2 3 4 5] ─next→ X
                //   後 左 [1 2] ─next→ 右 [3 4 5] ─next→ X     親へ仕切り 3（右の一番小さいキー）
                let mid = keys.len() / 2;
                let right_keys = keys.split_off(mid);
                let right_values = values.split_off(mid);
                let sep = *right_keys.first().ok_or_else(|| corrupt("split"))?;
                let right = self.allocate()?;
                self.store(
                    right,
                    &Node::Leaf {
                        keys: right_keys,
                        values: right_values,
                        next,
                    },
                )?;
                self.store(
                    id,
                    &Node::Leaf {
                        keys,
                        values,
                        next: right,
                    },
                )?;
                Ok(Some((sep, right)))
            }
            Node::Internal {
                mut keys,
                mut children,
            } => {
                let i = child_index(&keys, key);
                let child = *children.get(i).ok_or_else(|| corrupt("child"))?;
                let Some((sep, right)) = self.insert_into(child, key, value)? else {
                    return Ok(None);
                };
                keys.insert(i, sep);
                children.insert(i + 1, right);
                if keys.len() <= self.max_keys {
                    self.store(id, &Node::Internal { keys, children })?;
                    return Ok(None);
                }
                // 内部の節の分割（max_keys 4、キー 5 つ）: 真ん中のキーは、どちらにも残さず親へ上げる
                //   前 keys [10 20 30 40 50]、children [a b c d e f]
                //   後 左 keys [10 20] children [a b c]、右 keys [40 50] children [d e f]、親へ 30
                let mid = keys.len() / 2;
                let mut right_keys = keys.split_off(mid);
                let up = right_keys.remove(0);
                let right_children = children.split_off(mid + 1);
                let right = self.allocate()?;
                self.store(
                    right,
                    &Node::Internal {
                        keys: right_keys,
                        children: right_children,
                    },
                )?;
                self.store(id, &Node::Internal { keys, children })?;
                Ok(Some((up, right)))
            }
            Node::Free { .. } => Err(corrupt("reached a free page")),
        }
    }

    // ------------------------------------------------------------------ 消す

    fn min_keys(&self) -> usize {
        self.max_keys / 2
    }

    /// key を消す。あれば true
    pub fn delete(&mut self, key: u64) -> io::Result<bool> {
        let root = self.meta.root;
        let (removed, _) = self.delete_from(root, key)?;
        // root が内部の節で、キーが 0 になった（子が 1 つだけ）→ その子を root にし、木が 1 段低くなる
        if let Node::Internal { keys, children } = self.load(root)?
            && keys.is_empty()
        {
            self.meta.root = *children.first().ok_or_else(|| corrupt("root"))?;
            self.free(root)?;
        }
        self.save_meta()?;
        Ok(removed)
    }

    /// id の節の下から消す。返り値: (消したか, id の節がキーの下限を割ったか)
    fn delete_from(&mut self, id: PageId, key: u64) -> io::Result<(bool, bool)> {
        match self.load(id)? {
            Node::Leaf {
                mut keys,
                mut values,
                next,
            } => {
                let Ok(i) = keys.binary_search(&key) else {
                    return Ok((false, false));
                };
                keys.remove(i);
                values.remove(i);
                let under = keys.len() < self.min_keys();
                self.store(id, &Node::Leaf { keys, values, next })?;
                Ok((true, under))
            }
            Node::Internal { keys, children } => {
                let i = child_index(&keys, key);
                let child = *children.get(i).ok_or_else(|| corrupt("child"))?;
                let (removed, child_under) = self.delete_from(child, key)?;
                if !child_under {
                    return Ok((removed, false));
                }
                let (keys, children) = self.fix_child(keys, children, i)?;
                let under = keys.len() < self.min_keys();
                self.store(id, &Node::Internal { keys, children })?;
                Ok((removed, under))
            }
            Node::Free { .. } => Err(corrupt("reached a free page")),
        }
    }

    /// i 番目の子がキーの下限を割った。隣（左があれば左、なければ右）から 1 つ借りるか、隣とまとめる。
    /// 親の keys・children を直して返す（親のページを書くのは呼び出し元）
    fn fix_child(
        &mut self,
        mut keys: Vec<u64>,
        mut children: Vec<PageId>,
        i: usize,
    ) -> io::Result<(Vec<u64>, Vec<PageId>)> {
        // 左と右の組 (l, r) と、その間の仕切りの番号 sep_i を決める。i が左端なら、i と i+1 の組
        let (li, ri) = if i > 0 { (i - 1, i) } else { (i, i + 1) };
        let sep_i = li;
        let (Some(&lid), Some(&rid)) = (children.get(li), children.get(ri)) else {
            return Err(corrupt("sibling"));
        };
        let sep = *keys.get(sep_i).ok_or_else(|| corrupt("separator"))?;
        let min = self.min_keys();
        match (self.load(lid)?, self.load(rid)?) {
            (
                Node::Leaf {
                    keys: mut lk,
                    values: mut lv,
                    next: lnext,
                },
                Node::Leaf {
                    keys: mut rk,
                    values: mut rv,
                    next: rnext,
                },
            ) => {
                let child_is_left = i == li;
                if child_is_left && rk.len() > min {
                    // 右から借りる: 右の先頭を、左の末尾へ。仕切りは、右の新しい先頭
                    //   例: 左 [1]、右 [5 6 7]、仕切り 5 → 左 [1 5]、右 [6 7]、仕切り 6
                    lk.push(rk.remove(0));
                    lv.push(rv.remove(0));
                    *keys.get_mut(sep_i).ok_or_else(|| corrupt("separator"))? =
                        *rk.first().ok_or_else(|| corrupt("borrow"))?;
                } else if !child_is_left && lk.len() > min {
                    // 左から借りる: 左の末尾を、右の先頭へ。仕切りは、右の新しい先頭
                    rk.insert(0, lk.pop().ok_or_else(|| corrupt("borrow"))?);
                    rv.insert(0, lv.pop().ok_or_else(|| corrupt("borrow"))?);
                    *keys.get_mut(sep_i).ok_or_else(|| corrupt("separator"))? =
                        *rk.first().ok_or_else(|| corrupt("borrow"))?;
                } else {
                    // まとめる: 右の全部を左へ。右のページを空きに戻し、親から仕切りと右を外す
                    //   例: 左 [1]、右 [5 6]（借りられない）→ 左 [1 5 6]、左の next = 右の next
                    lk.append(&mut rk);
                    lv.append(&mut rv);
                    self.store(
                        lid,
                        &Node::Leaf {
                            keys: lk,
                            values: lv,
                            next: rnext,
                        },
                    )?;
                    self.free(rid)?;
                    keys.remove(sep_i);
                    children.remove(ri);
                    return Ok((keys, children));
                }
                self.store(
                    lid,
                    &Node::Leaf {
                        keys: lk,
                        values: lv,
                        next: lnext,
                    },
                )?;
                self.store(
                    rid,
                    &Node::Leaf {
                        keys: rk,
                        values: rv,
                        next: rnext,
                    },
                )?;
            }
            (
                Node::Internal {
                    keys: mut lk,
                    children: mut lc,
                },
                Node::Internal {
                    keys: mut rk,
                    children: mut rc,
                },
            ) => {
                let child_is_left = i == li;
                if child_is_left && rk.len() > min {
                    // 右から借りる（回転）: 親の仕切りが左へ下り、右の先頭のキーが親へ上がる。右の先頭の子は左の末尾へ
                    //   例: 親の仕切り 50、左 keys [10] children [a b]、右 keys [60 70 80] children [c d e f]
                    //       → 左 keys [10 50] children [a b c]、親の仕切り 60、右 keys [70 80] children [d e f]
                    lk.push(sep);
                    lc.push(rc.remove(0));
                    *keys.get_mut(sep_i).ok_or_else(|| corrupt("separator"))? = rk.remove(0);
                } else if !child_is_left && lk.len() > min {
                    // 左から借りる（逆向きの回転）
                    rk.insert(0, sep);
                    rc.insert(0, lc.pop().ok_or_else(|| corrupt("borrow"))?);
                    *keys.get_mut(sep_i).ok_or_else(|| corrupt("separator"))? =
                        lk.pop().ok_or_else(|| corrupt("borrow"))?;
                } else {
                    // まとめる: 左のキー + 仕切り + 右のキー、左の子 + 右の子
                    lk.push(sep);
                    lk.append(&mut rk);
                    lc.append(&mut rc);
                    self.store(
                        lid,
                        &Node::Internal {
                            keys: lk,
                            children: lc,
                        },
                    )?;
                    self.free(rid)?;
                    keys.remove(sep_i);
                    children.remove(ri);
                    return Ok((keys, children));
                }
                self.store(
                    lid,
                    &Node::Internal {
                        keys: lk,
                        children: lc,
                    },
                )?;
                self.store(
                    rid,
                    &Node::Internal {
                        keys: rk,
                        children: rc,
                    },
                )?;
            }
            _ => return Err(corrupt("siblings of different kinds")),
        }
        Ok((keys, children))
    }

    // ------------------------------------------------------------------ 確かめる

    /// 不変条件（上の 1〜5）を全部確かめ、形を返す。破れていれば、どこが破れたかの説明
    pub fn check(&mut self) -> Result<Shape, String> {
        let mut shape = Shape::default();
        let mut leaves_in_order = Vec::new();
        let root = self.meta.root;
        self.check_node(root, None, None, 1, true, &mut shape, &mut leaves_in_order)?;
        // 4. 葉の鎖: 一番左の葉から next でたどった順が、木を左からたどった葉の順と同じ
        let mut id = *leaves_in_order.first().ok_or("no leaves")?;
        let mut chain = Vec::new();
        let mut prev_key = None;
        while id != NONE {
            chain.push(id);
            if chain.len() > leaves_in_order.len() {
                return Err("leaf chain is longer than the leaves (loop?)".into());
            }
            let Ok(Node::Leaf { keys, next, .. }) = self.load(id) else {
                return Err(format!("chain reached non-leaf {id}"));
            };
            for k in keys {
                if prev_key.is_some_and(|p| p >= k) {
                    return Err(format!("keys out of order along the chain at {k}"));
                }
                prev_key = Some(k);
            }
            id = next;
        }
        if chain != leaves_in_order {
            return Err("leaf chain does not match tree order".into());
        }
        // 5. 空きの鎖
        let mut id = self.meta.free_head;
        while id != NONE {
            shape.free += 1;
            if shape.free > self.meta.page_count as usize {
                return Err("free list loops".into());
            }
            match self.load(id) {
                Ok(Node::Free { next }) => id = next,
                _ => return Err(format!("free list reaches used page {id}")),
            }
        }
        let used = shape.leaves + shape.internal;
        if used + shape.free + 1 != self.meta.page_count as usize {
            return Err(format!(
                "pages lost: used {used} + free {} + meta 1 != page_count {}",
                shape.free, self.meta.page_count
            ));
        }
        Ok(shape)
    }

    #[allow(clippy::too_many_arguments)]
    fn check_node(
        &mut self,
        id: PageId,
        lo: Option<u64>,
        hi: Option<u64>,
        depth: usize,
        is_root: bool,
        shape: &mut Shape,
        leaves: &mut Vec<PageId>,
    ) -> Result<(), String> {
        let node = self.load(id).map_err(|e| format!("page {id}: {e}"))?;
        let keys = match &node {
            Node::Leaf { keys, .. } | Node::Internal { keys, .. } => keys.clone(),
            Node::Free { .. } => return Err(format!("tree reaches free page {id}")),
        };
        // 2. 埋まり方
        if keys.len() > self.max_keys || (!is_root && keys.len() < self.min_keys()) {
            return Err(format!(
                "page {id} has {} keys (min {}, max {})",
                keys.len(),
                self.min_keys(),
                self.max_keys
            ));
        }
        // 3. 範囲: lo ≤ キー < hi、並びは小さい順
        for w in keys.windows(2) {
            if let [a, b] = w
                && a >= b
            {
                return Err(format!("page {id}: keys not sorted"));
            }
        }
        if keys
            .iter()
            .any(|&k| lo.is_some_and(|l| k < l) || hi.is_some_and(|h| k >= h))
        {
            return Err(format!(
                "page {id}: key outside separator range {lo:?}..{hi:?}"
            ));
        }
        match node {
            Node::Leaf { .. } => {
                // 1. 葉の深さがそろう
                if shape.height != 0 && shape.height != depth {
                    return Err(format!(
                        "leaf {id} at depth {depth}, others at {}",
                        shape.height
                    ));
                }
                shape.height = depth;
                shape.leaves += 1;
                shape.keys += keys.len();
                leaves.push(id);
            }
            Node::Internal { children, .. } => {
                if children.len() != keys.len() + 1 {
                    return Err(format!(
                        "page {id}: {} keys but {} children",
                        keys.len(),
                        children.len()
                    ));
                }
                if is_root && keys.is_empty() {
                    return Err("internal root without keys".into());
                }
                shape.internal += 1;
                for (j, &c) in children.iter().enumerate() {
                    let clo = if j == 0 { lo } else { keys.get(j - 1).copied() };
                    let chi = keys.get(j).copied().or(hi);
                    self.check_node(c, clo, chi, depth + 1, false, shape, leaves)?;
                }
            }
            Node::Free { .. } => {}
        }
        Ok(())
    }
}

/// 木の形（check が返す）
#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub struct Shape {
    pub height: usize,
    pub leaves: usize,
    pub internal: usize,
    pub keys: usize,
    pub free: usize,
}
