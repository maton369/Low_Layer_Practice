// 読む順番 4/4
//   前に読む: src/btree.rs
//   次に読む: tests/prop.rs、examples/observe.rs
//
// ディスク上の B+ 木（標準ライブラリだけ）。
//   page（ページの形）→ pool（ページのキャッシュと置き換え）→ btree（探す・入れる・消す・範囲・不変条件）

pub mod btree;
pub mod page;
pub mod pool;

pub use btree::{BTree, Options, Shape};
pub use pool::{Policy, Stats};
