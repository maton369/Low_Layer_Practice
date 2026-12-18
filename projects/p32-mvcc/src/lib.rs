// 読む順番 3/3
//   前に読む: src/db.rs
//   次に読む: tests/mvcc.rs、examples/observe.rs
//
// MVCC のキーバリューストア（標準ライブラリだけ。CRC は p30 の kvlog を使う）。
//   wal（commit のログ、復旧）→ db（版の表、トランザクション、分離のレベル、古い版の掃除）

pub mod db;
pub mod wal;

pub use db::{Db, Error, Level, Options, Recovered, Txn};
