# p46-db_ops: DB を運用の側から見る

2026-12-18 の外部の評価（GPT。`docs/adr/0002-curriculum-review.md`）で「早くから入れるべき」「足りない」とされた分野を、projects の形で足した課題。**状態: 実演あり**（入門: `docs/db_ops_basics.md`）。

**公開の条件**: 独自の課題なので、実演も公開する。

## 目的

実務で毎日触る側から DB を見る。EXPLAIN で実行計画を読み、インデックスの有無で何が変わるかを計測する。ロックの待ちとデッドロック、分離レベルの違い、バックアップと復元、スキーマの移行と N+1 を、Docker の PostgreSQL で再現する。

## 前提と言語

- 前提: p32（MVCC・分離のレベル）、p31（B+ 木・ページキャッシュ）
- 言語・道具: SQL・シェル（PostgreSQL 17、`postgres:17-alpine` のコンテナ）

## 実演（`demos/run.sh`）

| 節 | すること | 確かめ（CHECK） |
|---|---|---|
| 1 | 実行計画: インデックスの有無、使われない 3 つの場合（列に計算・多すぎる行・関数）、古い統計 | 5 |
| 2 | 錠とデッドロック: 待っている間の pg_stat_activity・pg_locks、どちらが止められるか | 1 |
| 3 | 分離のレベル: ロスト更新（READ COMMITTED・REPEATABLE READ・UPDATE の中で足す）、書き込みスキュー（REPEATABLE READ・SERIALIZABLE） | 3 |
| 4 | 2 つの表の間の送金が続く間の pg_dump と復元、表ごとの dump との比較 | 2 |
| 5 | 移行: 錠の待ち行列と lock_timeout、表を書き直す ALTER（relfilenode） | 2 |
| 6 | N+1 と JOIN の、文の数（pg_stat_statements）と時間 | 1 |

`make demo` で全部を表示し、`make test` で確かめが全部通れば 0 で終わる（AGENTS.md §7 に従い、`--memory 1g --cpus 2` の 1 つのコンテナで動かす）。

## 完了条件

- `make test` がすべて通ること。
- 下の問いに答えられること。

## 説明できるか

1. インデックスがあるのに使われないのは、どんなときか（3 つ以上）。使われないのが正しいのは、どんなときか
2. スキーマの移行で、列の追加と削除をアプリの配布とどの順にすると止まらないか。ALTER が一瞬で終わるものでも、サービスが止まるのはなぜか
3. デッドロックで、PostgreSQL はどちらのトランザクションを止めるか。どう防ぐか
4. READ COMMITTED で、ロスト更新が起きる書き方と起きない書き方の違いは何か
5. pg_dump は、書き込みが続く間でも、なぜ一貫した写真を取れるのか

## 発展

- PITR（WAL のアーカイブと当て直し）
- `CREATE INDEX CONCURRENTLY` と、途中で失敗したときに残る無効なインデックス
- `auto_explain`・`pg_stat_statements` で、遅いクエリを見つける
- アプリとの間にネットワークの遅延を入れて、N+1 の差を測る

## 参考

- PostgreSQL 17 の文書: 14 章（性能のヒント）、13 章（並行制御）、25 章（バックアップと復元）
- PostgreSQL 17.11 の `src/backend/storage/lmgr/proc.c`（CheckDeadLock）・`deadlock.c`
