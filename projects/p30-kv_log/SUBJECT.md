# p30-kv_log: ログ型のキーバリューストア

元のカリキュラムのモジュール 05 を、projects の形（仕様 → 前提の資料 → 解答を読む）に移した課題（2026-12-18 の学習者の指示。`projects/README.md`）。**状態: 解答あり**（入門: `docs/kv_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く）。

## 目的

書き込みをファイルの末尾に追記し、メモリのハッシュ表で位置を引く KV ストア（Bitcask 型）を作る。fsync・途中で止まったファイルからの復旧・圧縮（compaction）を、壊したファイルと kill -9 で確かめる。

## 前提と言語

- 前提: p03、02-6（p21）
- 言語: Rust（標準ライブラリだけ）

## 仕様

ライブラリ（`src/lib.rs`）:

- `Store::open(dir, Options { sync, max_segment, .. })`: 全部のセグメントを番号の順に読み直す。最後のセグメントの末尾の切れた・壊れたレコードは切り捨てる。最後でないセグメントの壊れは `Error::Corrupt`。`*.tmp` は消す
- `put`・`delete`（削除の印を書く）・`get`（読んだレコードの CRC も確かめる）
- レコード: `[crc32 4][key 長 4][val 長 4][key][value]`（リトルエンディアン。val 長 0xffffffff は削除の印）。key 64 KiB・value 64 MiB まで
- `sync` なら put・delete のたびに fdatasync。セグメントを作ったとき・圧縮の後は、ディレクトリも fsync
- `compact`: 生きている値を一時ファイルに書いて fsync → rename → ディレクトリを fsync → 古いセグメントを番号の小さい順に消す → 新しい空のセグメント

命令（`src/main.rs`）: `kvlog <dir> put|get|del|compact|stats|load|check|bench`

## 完了条件

- `make test` がすべて通ること。
- 下の問いに答えられること。

## テスト

`tests/run_tests.sh`:

- `cargo clippy -D warnings`（`Cargo.toml` で添字を禁じている）
- `cargo test`（`tests/store.rs`、9 つ）: CRC の既知の値、どこで切れても・どの 1 ビットが壊れても正しく読めたことにならない、put・get・delete と開き直し、セグメントの切り替え、最後のレコードを全部の長さで切って復旧・書き足し、最後と古いセグメントの壊れ、圧縮の大きさと値、圧縮の途中の 5 か所で止めて開き直す
- 書いている途中で kill -9（fsync あり・なし、各 10 回）: 「ok」を返した書き込みが全部残り、2 回目に開いたときは切り捨てが起きない
- 命令: put・get・del・compact

`make validate` はスターターでテストが失敗することを、`tests/mutants.sh` はわざと誤りを入れた 7 つの版が、それぞれ失敗することを確かめる。

## 説明できるか

1. write が成功しても、電源が落ちるとデータが失われうるのはなぜか（ページキャッシュと fsync）。kill -9 では失われないのはなぜか
2. ログの最後のレコードが途中で切れていたら、どう見分けて捨てるか（チェックサム）。古いセグメントの壊れを、同じように捨ててはいけないのはなぜか
3. 削除の印がないと、何が起きるか
4. 圧縮で、古いセグメントを消す順番が大事なのはなぜか
5. ファイルの fsync だけでなく、ディレクトリの fsync が要るのはどんなときか

## 発展

- グループコミット（複数の put をまとめて 1 回 fsync）
- hint file（開くときに、値を読まずに keydir を作る）
- 複数のスレッドから読む（RwLock）、圧縮を書き込みと並べて行う
- 電源の断を、dm-flakey や仮想機械で起こして確かめる

## 参考

- Bitcask: A Log-Structured Hash Table for Fast Key/Value Data（Basho、2010）
- LevelDB 1.23 の `doc/log_format.md`・`db/log_reader.cc`
- man: `fsync(2)`、`rename(2)`、`proc(5)` の `/proc/meminfo`
