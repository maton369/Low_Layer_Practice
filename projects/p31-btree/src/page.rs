// 読む順番 1/4（全体の順番は docs/btree_basics.md の「読む順番」）
//   前に読む: docs/btree_basics.md
//   次に読む: src/pool.rs
//   このファイルを使う: src/btree.rs、src/pool.rs（PAGE_SIZE）
//
// ページ（4096 バイト）の形。木の節（ノード）1 つが、ページ 1 つ。数はリトルエンディアン。
//
//   葉（kind 1）: キーと値の組を、キーの順に並べる。next は右隣の葉（範囲検索で、葉から葉へたどる）
//   ┌ kind 1 ┬ 0 ┬ 数 n 2 ┬ next 4 ┬ key 8 × n ┬ value 8 × n ┬ 残りは 0 ┐
//
//   内部の節（kind 2）: キー n 個と、子 n+1 個。keys[i] は「children[i+1] より下の、一番小さいキー以下」の仕切り
//   ┌ kind 1 ┬ 0 ┬ 数 n 2 ┬ 0 4 ┬ key 8 × n ┬ child 4 × (n+1) ┐
//
//       例: keys [20, 40]、children [A, B, C]
//           A: キー < 20     B: 20 ≤ キー < 40     C: 40 ≤ キー
//
//   空きページ（kind 3）: next に、次の空きページ（空きページを鎖でつなぐ）
//
//   メタ（ページ 0）: magic 8 ┬ root 4 ┬ ページの数 4 ┬ 空きの先頭 4 ┬ max_keys 4
//
// 1 ページに入る数: 葉は (4096 − 8) / 16 = 255 組、内部の節は (4096 − 8 − 4) / 12 = 340 キー。
// この課題では、葉と内部の節の上限を同じ max_keys（既定 255）にする（テストでは 4 などの小さい値にして、木を深くする）。

pub const PAGE_SIZE: usize = 4096;
pub type PageId = u32;
/// 「ない」（次の葉がない、空きページがない）
pub const NONE: PageId = u32::MAX;
pub const HEADER: usize = 8;
pub const MAX_KEYS_LIMIT: usize = (PAGE_SIZE - HEADER) / 16;

pub type Page = [u8; PAGE_SIZE];

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Node {
    Leaf {
        keys: Vec<u64>,
        values: Vec<u64>,
        next: PageId,
    },
    Internal {
        keys: Vec<u64>,
        children: Vec<PageId>,
    },
    Free {
        next: PageId,
    },
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Meta {
    pub root: PageId,
    pub page_count: u32,
    pub free_head: PageId,
    pub max_keys: u32,
}

const MAGIC: &[u8; 8] = b"P31BTREE";

fn put(page: &mut Page, off: usize, bytes: &[u8]) {
    if let Some(dst) = page.get_mut(off..off + bytes.len()) {
        dst.copy_from_slice(bytes);
    }
}

fn get_u16(page: &Page, off: usize) -> Option<u16> {
    Some(u16::from_le_bytes(page.get(off..off + 2)?.try_into().ok()?))
}
fn get_u32(page: &Page, off: usize) -> Option<u32> {
    Some(u32::from_le_bytes(page.get(off..off + 4)?.try_into().ok()?))
}
fn get_u64(page: &Page, off: usize) -> Option<u64> {
    Some(u64::from_le_bytes(page.get(off..off + 8)?.try_into().ok()?))
}

/// 節をページのバイトにする。
///   例: 葉 keys [5, 9]、values [50, 90]、next 7 →
///   [01 00 02 00][07 00 00 00][05 0 … ][09 0 … ][50 0 … ][90 0 … ][0 …]
pub fn encode(node: &Node) -> Page {
    let mut p = [0u8; PAGE_SIZE];
    match node {
        Node::Leaf { keys, values, next } => {
            put(&mut p, 0, &[1]);
            put(&mut p, 2, &(keys.len() as u16).to_le_bytes());
            put(&mut p, 4, &next.to_le_bytes());
            for (i, (k, v)) in keys.iter().zip(values).enumerate() {
                put(&mut p, HEADER + i * 8, &k.to_le_bytes());
                put(&mut p, HEADER + keys.len() * 8 + i * 8, &v.to_le_bytes());
            }
        }
        Node::Internal { keys, children } => {
            put(&mut p, 0, &[2]);
            put(&mut p, 2, &(keys.len() as u16).to_le_bytes());
            for (i, k) in keys.iter().enumerate() {
                put(&mut p, HEADER + i * 8, &k.to_le_bytes());
            }
            for (i, c) in children.iter().enumerate() {
                put(&mut p, HEADER + keys.len() * 8 + i * 4, &c.to_le_bytes());
            }
        }
        Node::Free { next } => {
            put(&mut p, 0, &[3]);
            put(&mut p, 4, &next.to_le_bytes());
        }
    }
    p
}

/// ページを節にする。形が壊れていれば None（数がページに入りきらない、知らない kind）
pub fn decode(p: &Page) -> Option<Node> {
    let kind = *p.first()?;
    let n = usize::from(get_u16(p, 2)?);
    match kind {
        1 if n <= MAX_KEYS_LIMIT => {
            let keys = (0..n)
                .map(|i| get_u64(p, HEADER + i * 8))
                .collect::<Option<Vec<_>>>()?;
            let values = (0..n)
                .map(|i| get_u64(p, HEADER + n * 8 + i * 8))
                .collect::<Option<Vec<_>>>()?;
            Some(Node::Leaf {
                keys,
                values,
                next: get_u32(p, 4)?,
            })
        }
        2 if HEADER + n * 8 + (n + 1) * 4 <= PAGE_SIZE => {
            let keys = (0..n)
                .map(|i| get_u64(p, HEADER + i * 8))
                .collect::<Option<Vec<_>>>()?;
            let children = (0..=n)
                .map(|i| get_u32(p, HEADER + n * 8 + i * 4))
                .collect::<Option<Vec<_>>>()?;
            Some(Node::Internal { keys, children })
        }
        3 => Some(Node::Free {
            next: get_u32(p, 4)?,
        }),
        _ => None,
    }
}

pub fn encode_meta(m: &Meta) -> Page {
    let mut p = [0u8; PAGE_SIZE];
    put(&mut p, 0, MAGIC);
    put(&mut p, 8, &m.root.to_le_bytes());
    put(&mut p, 12, &m.page_count.to_le_bytes());
    put(&mut p, 16, &m.free_head.to_le_bytes());
    put(&mut p, 20, &m.max_keys.to_le_bytes());
    p
}

pub fn decode_meta(p: &Page) -> Option<Meta> {
    if p.get(0..8)? != MAGIC {
        return None;
    }
    Some(Meta {
        root: get_u32(p, 8)?,
        page_count: get_u32(p, 12)?,
        free_head: get_u32(p, 16)?,
        max_keys: get_u32(p, 20)?,
    })
}
