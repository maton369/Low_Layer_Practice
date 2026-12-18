// 読む順番 4/5
//   前に読む: src/store.rs
//   次に読む: src/main.rs
//
// ログ型のキーバリューストア（Bitcask 型）。標準ライブラリだけ。
//   record（1 レコードの形と CRC）→ store（追記・keydir・読み直し・圧縮）

pub mod crc32;
pub mod record;
pub mod store;

pub use store::{CrashPoint, Error, Options, Recovery, Store};
