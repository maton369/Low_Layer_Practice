// p31-btree のスターター: B+ 木（src/btree.rs をこの形から書く）。
// make validate は、この版でテストが失敗することを確かめる。
//
// 書く順番の目安（HINTS.md）:
//   1. open（メタと空の葉）、get（root から葉まで下りる）
//   2. insert（葉の分割、内部の節の分割、root の分割で 1 段高くなる）
//   3. range（葉の鎖をたどる）
//   4. delete（借りる・まとめる・root が空になったら 1 段低くなる）、空きページの鎖
//   5. check（不変条件）

use std::io;
use std::path::Path;

use crate::page::{MAX_KEYS_LIMIT, PageId};
use crate::pool::{Policy, Stats};

#[derive(Debug, Clone, Copy)]
pub struct Options {
    pub max_keys: usize,
    pub pool_pages: usize,
    pub policy: Policy,
}

impl Default for Options {
    fn default() -> Self {
        Options { max_keys: MAX_KEYS_LIMIT, pool_pages: 64, policy: Policy::Lru }
    }
}

pub struct BTree {}

impl BTree {
    pub fn open(_path: impl AsRef<Path>, _opts: Options) -> io::Result<BTree> {
        Ok(BTree {}) // TODO
    }
    pub fn get(&mut self, _key: u64) -> io::Result<Option<u64>> {
        Ok(None) // TODO
    }
    pub fn insert(&mut self, _key: u64, _value: u64) -> io::Result<()> {
        Ok(()) // TODO
    }
    pub fn delete(&mut self, _key: u64) -> io::Result<bool> {
        Ok(false) // TODO
    }
    pub fn range(&mut self, _lo: u64, _hi: u64) -> io::Result<Vec<(u64, u64)>> {
        Ok(vec![]) // TODO
    }
    pub fn flush(&mut self) -> io::Result<()> {
        Ok(())
    }
    pub fn stats(&self) -> Stats {
        Stats::default()
    }
    pub fn reset_stats(&mut self) {}
    pub fn resident_pages(&self) -> Vec<PageId> {
        vec![]
    }
    pub fn check(&mut self) -> Result<Shape, String> {
        Err("TODO".into())
    }
}

#[derive(Debug, Default, Clone, Copy, PartialEq, Eq)]
pub struct Shape {
    pub height: usize,
    pub leaves: usize,
    pub internal: usize,
    pub keys: usize,
    pub free: usize,
}
