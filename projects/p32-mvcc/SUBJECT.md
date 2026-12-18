# p32-mvcc: トランザクションと MVCC

元のカリキュラムのモジュール 05 を、projects の形（仕様 → 前提の資料 → 解答を読む）に移した課題（2026-12-18 の学習者の指示。`projects/README.md`）。**状態: 解答あり**（入門: `docs/mvcc_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く）。

## 目的

WAL（先に書くログ）でクラッシュから戻し、複数の版を持つ（MVCC）ことで、読み取りが書き込みを待たないスナップショット分離を作る。異常（ロスト更新・書き込みスキュー）を再現し、分離のレベルで防ぐ。

## 前提と言語

- 前提: p31、p30（WAL の形と復旧。CRC は p30 の `kvlog::crc32` を使う）
- 言語: Rust（標準ライブラリだけ）

## 仕様

- `Db::open(path, Options { sync })`: WAL を当て直して版の表を作る。末尾の切れたレコードは切り捨てる
- `Db::begin(Level)` → `Txn`: `get`（自分の書き込み、なければ start_ts のスナップショット）、`put`・`delete`（commit まで手元）、`commit`（衝突なら `Error::Conflict`）、`abort`（drop でも同じ）
- `Level`: `LastWriterWins`（確かめない）、`Snapshot`（書くキーに begin 後の版があれば abort）、`Serializable`（さらに読んだキーも）
- commit: commit_lock を取り、衝突を確かめ、WAL に書いて fsync（sync のとき）してから、版の表に足す。読む人は commit_lock を取らない
- `Db::gc`: 動いているトランザクションの一番古い start_ts より前の、読まれない版を消す

## 完了条件

- `make test` がすべて通ること。
- 下の問いに答えられること。

## テスト

`tests/run_tests.sh`: clippy、`cargo test`（`tests/mvcc.rs`、7 つ）:

- スナップショット（begin 後の commit は見えない、自分の書き込み、abort、削除）
- ロスト更新（LastWriterWins で起き、Snapshot・Serializable で防ぐ）、書き込みスキュー（Snapshot で起き、Serializable で防ぐ）
- 8 スレッドの送金で合計が変わらず、並行して読む人はいつも合計が同じスナップショットを見る
- WAL の開き直し、最後のレコードを全部の長さで切る、fsync なしで電源が落ちると commit が消える
- gc が、動いているトランザクションの読む版を消さない

`make validate` はスターターでテストが失敗することを、`tests/mutants.sh` はわざと誤りを入れた 7 つの版が、それぞれ失敗することを確かめる。観測は `make observe`。

## 説明できるか

1. スナップショット分離で起きる書き込みスキューとは何か。直列化可能にするには何が足りないか（この課題の Serializable に、まだ足りないものは何か）
2. WAL の commit の記録を fsync する前に「成功」を返すと何が起きるか
3. 読む人が書く人を待たないのは、どの作りによるか。commit の fsync の間、読む人は何を待つか
4. 長く動くトランザクションがあると、何が起きるか
5. 書き込みを commit まで手元に置くと、復旧に undo が要らないのはなぜか

## 発展

- グループコミット（commit を集めて 1 回 fsync）
- 範囲の読み（ファントムを防ぐ）、SSI
- チェックポイント（WAL を短くする）

## 参考

- Badger 4.5.0 の `txn.go`
- A Critique of ANSI SQL Isolation Levels（Berenson ほか、1995）
- Designing Data-Intensive Applications 7 章
