// p32-mvcc のスターター: 版の表とトランザクション（src/db.rs をこの形から書く）。
// make validate は、この版でテストが失敗することを確かめる。
//
// 書く順番の目安（HINTS.md）:
//   1. 版の表と begin・get（start_ts 以下で一番新しい版）、put・delete は手元に置く
//   2. commit: WAL に書いてから表に足す。開くときに WAL を当て直す
//   3. 分離のレベル: Snapshot は書くキー、Serializable は読んだキーも、begin の後の版がないか確かめる
//   4. gc: 動いているトランザクションの一番古い start_ts

use std::io;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Level {
    LastWriterWins,
    Snapshot,
    Serializable,
}

#[derive(Debug)]
pub enum Error {
    Conflict { key: Vec<u8> },
    Io(io::Error),
}

#[derive(Debug, Clone, Copy)]
pub struct Options {
    pub sync: bool,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Recovered {
    pub commits: usize,
    pub truncated_bytes: u64,
}

pub struct Db {
    path: PathBuf,
}

impl Db {
    pub fn open(path: impl AsRef<Path>, _opts: Options) -> io::Result<(Db, Recovered)> {
        Ok((Db { path: path.as_ref().to_path_buf() }, Recovered { commits: 0, truncated_bytes: 0 })) // TODO
    }
    pub fn path(&self) -> &Path {
        &self.path
    }
    pub fn begin(&self, _level: Level) -> Txn<'_> {
        Txn { _db: self } // TODO
    }
    pub fn version_count(&self) -> usize {
        0 // TODO
    }
    pub fn gc(&self) -> usize {
        0 // TODO
    }
    #[doc(hidden)]
    pub fn simulate_power_loss(self) -> io::Result<()> {
        Ok(())
    }
}

pub struct Txn<'a> {
    _db: &'a Db,
}

impl Txn<'_> {
    pub fn start_ts(&self) -> u64 {
        0
    }
    pub fn get(&mut self, _key: &[u8]) -> Option<Vec<u8>> {
        None // TODO
    }
    pub fn put(&mut self, _key: &[u8], _value: &[u8]) {}
    pub fn delete(&mut self, _key: &[u8]) {}
    pub fn commit(self) -> Result<u64, Error> {
        Ok(0) // TODO
    }
    pub fn abort(self) {}
}
