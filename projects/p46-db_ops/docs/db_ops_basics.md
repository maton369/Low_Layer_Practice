# DB を運用の側から見る入門（p46-db_ops）

p30〜p32 では、ログ・B+ 木・MVCC を自分で作りました。この課題では、同じものを、実務で毎日触る PostgreSQL の側から見ます。

- 実行計画を読む。
- インデックスが使われない理由を見分ける。
- 錠の待ちとデッドロックを、待っている最中に覗く。
- 分離のレベルの違いを、エラーとして見る。
- 一貫したバックアップを取る。
- 移行の ALTER がサービスを止める仕組みを見る。
- N+1 の数え方を知る。

実演は `demos/run.sh` です。PostgreSQL 17.11（`postgres:17-alpine`）のコンテナの中で、14 の「確かめ」（CHECK）付きで動きます。

結果（2026-12-19）:

- `make test`: 14 の確かめが、3 回続けて全部通りました。
- この課題は、作ったコードを試す課題ではありません。「誤りを入れた版」（mutants）は作っていません。
- 各 CHECK は、外れうる主張（例: 「READ COMMITTED では 110 になる」）として書きました。最初の実行で 2 つが外れ、その原因はデータの作り方の誤りでした（6 節）。

## 読む順番

```
  0 docs/db_ops_basics.md（この資料）
  1 前提: p31（B+ 木 = インデックス、ページキャッシュ）、p32（MVCC・分離のレベル・WAL）
  2 demos/run.sh（節ごとに: 何をして、何を確かめるか）→ make demo の出力
  3 実物: PostgreSQL 17.11 の src/backend/storage/lmgr/deadlock.c・proc.c（labs/oss/postgresql-17.11）
```

## 1. 実行計画とインデックス（SUBJECT の問い 1）

`EXPLAIN (ANALYZE)` は、実行計画を表示したうえで、実際に実行します。各ノード（Seq Scan・Index Scan など）の、実際の行数と時間を示します。

【観測】注文 30 万行（17 MB）で、`WHERE customer_id = 4242` を実行しました。

| | 計画 | 実行時間 |
|---|---|---|
| インデックスなし | Parallel Seq Scan（30 万行を、2 つのプロセスで全部読む） | 11.6 ms |
| `orders (customer_id)` にインデックス | Bitmap Index Scan → Bitmap Heap Scan（6 行） | 0.13 ms |

インデックスは、p31 で作った B+ 木と同じものです。キー → 行の場所（ページ番号と、ページの中の番号）を持ちます。Bitmap Heap Scan は、インデックスで見つけた行の場所をページの順に並べてから、表のページを読みます。同じページを何度も読まないためです。

### インデックスがあるのに使われない場合

| 場合 | 例 | 計画 | 直し方 |
|---|---|---|---|
| (a) 列に計算をかける | `customer_id + 0 = 4242` | Parallel Seq Scan | 列はそのまま比べる（`customer_id = 4242`） |
| (b) 当てはまる行が多すぎる | `status = 'shipped'`（95%） | Parallel Seq Scan（`pending` 5% は Index Scan） | 正しい判断。直さない |
| (c) 関数をかける | `lower(email) = '…'`（email にインデックス） | Seq Scan | 式のインデックス `ON customers (lower(email))` |

- (a)・(c): インデックスは「列の値」の順に並んでいます。`customer_id + 0` や `lower(email)` の順には並んでいないので、使えません。
- (b): 95% の行を読むなら、インデックスから 1 行ずつ表のページへ飛ぶより、表を頭から全部読む方が速くなります。表を頭から読むのは、ディスクを順番に読むことになるからです。
  - プランナーは、`pg_stats` の値の割合で判断しました。【観測】`shipped` 0.951、`pending` 0.049 でした。

### 古い統計

【観測】`events` 表で、自動の ANALYZE を止めて試しました。

1. 1000 行を入れて ANALYZE しました。
2. その後に、`view` を 20 万行入れました。
3. `WHERE kind = 'view'` の見積もりは **1 行**で、実際は 20 万行でした。
4. ANALYZE すると、見積もりは 200022 行になりました。

見積もりが 1 行のままだと、プランナーは「少ないはず」と考えます。そのため、Nested Loop など、行が多いと極端に遅い計画を選ぶことがあります。大量に読み込んだ直後のクエリが遅いときは、まず見積もり（`rows=`）と実際（`actual rows=`）の差を見ます。

## 2. 錠の待ちとデッドロック

A は行 1 → 行 2、B は行 2 → 行 1 の順に更新しました。

【観測】1.15 秒の時点で、`pg_stat_activity` と `pg_locks` を見ました。

```
 who | wait_event_type |  wait_event   | blocked_by
 A   | Lock            | transactionid | {B の pid}          ← A は、B の transactionid の ShareLock を待っている
 B   | Timeout         | PgSleep       | {}

 who | locktype      | mode          | granted
 A   | transactionid | ShareLock     | f                     ← 取れていない
 B   | transactionid | ExclusiveLock | t                     ← B 自身のトランザクションの番号の錠
```

行の錠は、行の頭（xmax）にトランザクションの番号を書くことで表します（p32 の版と同じ考え）。行を待つ人は、「そのトランザクションが終わるのを待つ」こと、つまり transactionid の ShareLock を待つことになります【推測（heapam.c は読んでいない。pg_locks の見え方から）】。

その後、B が行 1 を待ち、輪ができました。PostgreSQL は B を止めました。

```
ERROR:  deadlock detected
DETAIL:  Process 169 waits for ShareLock on transaction 795; blocked by process 168.
         Process 168 waits for ShareLock on transaction 796; blocked by process 169.
```

**どちらが止められるか**: PostgreSQL 17.11 の `proc.c` の `CheckDeadLock` を読みました【観測（ソースを読んだ）】。

- 錠を `deadlock_timeout` の間待ったプロセスが、自分で `DeadLockCheck(MyProc)` を呼びます。
- 輪が見つかれば、自分を待ちの列から外し、自分がエラーになります。

この実演の流れは、次のとおりです（deadlock_timeout は 200ms にしている）。

1. A は 1.0 秒から待ち、1.2 秒に確かめましたが、B はまだ待っていなかったので、輪はありませんでした。
2. B は 1.3 秒から待ち、1.5 秒に確かめて輪を見つけ、B が止まりました。
3. A は commit しました（結果: 1=90, 2=110）。

**防ぎ方**: 全員が、行を同じ順番（例: id の小さい順）に錠をかけます。p10 の哲学者の資源の順番と同じです。

## 3. 分離のレベル

PostgreSQL の分離のレベルと、p32 で作ったものの対応です。

| PostgreSQL | p32 で作ったもの | 衝突したときのエラー |
|---|---|---|
| READ COMMITTED（既定） | （文ごとに新しいスナップショット。p32 にはない） | なし。UPDATE は、相手の commit を待ってから、新しい値の上で行う |
| REPEATABLE READ | Snapshot（先に commit した方が勝つ） | `could not serialize access due to concurrent update` |
| SERIALIZABLE | Serializable（読んだものも確かめる） | `could not serialize access due to read/write dependencies among transactions` |

【観測】ロスト更新を試しました。A と B が balance（100）を読み、アプリの側で 10 を足して書き戻しました。

- READ COMMITTED: 最後は **110** で、片方の足し算が消えました。エラーはありません。
- REPEATABLE READ: 後から書いた B が `could not serialize access due to concurrent update` で止まりました。B は、やり直す必要があります。
- READ COMMITTED でも、`UPDATE … SET balance = balance + 10` と UPDATE の中で足せば、120 になりました。B の UPDATE は、A の commit を待ってから、commit された新しい行の上で計算し直します。**読んでからアプリで計算して書く書き方が、ロスト更新を生みます。**

【観測】書き込みスキュー（当番 2 人が同時に休む）を試しました。

- REPEATABLE READ: 両方が commit され、当番が 0 人になりました。
- SERIALIZABLE: alice が `… read/write dependencies …` で止まり、当番は 1 人でした。

PostgreSQL の SERIALIZABLE は、SSI（Serializable Snapshot Isolation）です。読んだ範囲も追うので、p32 の「読んだキーだけを確かめる」方法では見逃すファントムも防ぎます【推測（predicate.c は読んでいない）】。

**SERIALIZABLE を使うなら**: 直列化の失敗（SQLSTATE 40001）は、正常な結果の 1 つです。アプリは、トランザクションごとやり直す作りにします。

## 4. バックアップと復元

【観測】`bank` から `vault` へ 1 ずつ移す送金（1 つのトランザクションで 2 つの表を書く。合計はいつも 100000）を続けながら、dump しました。

| 方法 | 戻した bank + vault |
|---|---|
| データベース全体を、1 回の `pg_dump` | 100000 |
| 表ごとに、別々の `pg_dump -t` を 2 回 | 100051（2 回の間に進んだ送金の分だけずれる） |

- `pg_dump` は、全部の表を 1 つのトランザクション（スナップショット）の中で読みます。そのため、表をまたいで一貫しています。読みは書きを待たない（MVCC）ので、送金も止まりません。
- 表ごとに別々に dump すると、それぞれ別の時点の写真になります。
- 1 回の dump（約 4 MB）で、注文 30 万行とインデックス 3 つが戻りました。

**この課題でしていないこと**: `pg_dump` は、取った時点に戻すだけです。「障害の直前まで」戻すには、WAL を残しておき（アーカイブ）、ベースバックアップに WAL を当て直す方法（PITR）が要ります。p32 の WAL の当て直しを、ずっと長くしたものです。また、**戻せることを確かめていないバックアップは、バックアップではない**ので、実務では定期的に戻す練習をします。

## 5. スキーマの移行（SUBJECT の問い 2）

### 錠の待ち行列

【観測】3 つのセッションを次のように動かしました。

1. A: orders を読むトランザクションを開いたまま 2 秒置く。普通の SELECT なので、軽い錠（ACCESS SHARE）です。
2. B: `ALTER TABLE orders ADD COLUMN note text`。これには、一番強い錠（ACCESS EXCLUSIVE）が要ります。
3. C: 普通の `SELECT count(*) FROM orders WHERE id = 1`。

| | C の SELECT の時間 |
|---|---|
| そのまま | **1408 ms** |
| B に `SET lock_timeout = '100ms'` | 3 ms（B は `canceling statement due to lock timeout`） |

- B の ALTER は、A の終わりを待ちます。
- C の SELECT は、A とは衝突しません。しかし、錠の待ち行列で B の後ろに並ぶので、B と一緒に待たされます。
- ALTER 自体は一瞬で終わるものでも、長いトランザクションが 1 つあるだけで、その表への全部のクエリが止まります。
- 移行では、`lock_timeout` を短く付けて、取れなければあきらめて、やり直します。

### 表を書き直す ALTER

【観測】30 万行の orders に、列を足しました。`relfilenode` は、表のデータのファイルの番号です。変われば、ファイルを作り直したことになります。

| ALTER | 時間 | ファイル |
|---|---|---|
| `ADD COLUMN flag int NOT NULL DEFAULT 0` | 3 ms | 変わらない（16393） |
| `ADD COLUMN noise float8 NOT NULL DEFAULT random()` | 549 ms | 変わる（16393 → 16495） |

- 定数の DEFAULT は、PostgreSQL 11 から「表の定義に覚えておくだけ」になり、行を書き換えません【推測（版の履歴は、リリースノートで確かめていない）】。
- `random()` のように呼ぶたびに違う値は、行ごとに違う値を書く必要があります。そのため、ACCESS EXCLUSIVE の錠を持ったまま、表全体を書き直します。大きな表では、この間、全部が止まります。

### 止めずに移行する順番（expand / contract）

列の名前を `name` から `full_name` に変える場合を例にします。アプリの新旧が同時に動く時間があるのが前提です。

1. **足す（expand）**: `full_name` 列を足す（定数の DEFAULT か NULL を許す。書き直さない、`lock_timeout` 付き）。
2. **両方に書く**: アプリを配布し、`name` と `full_name` の両方に書く。読むのは `name` のまま。
3. **写す**: 古い行の `full_name` を、小さな塊に分けて埋める（1 回の大きな UPDATE は、長い錠と大量の WAL を生む）。
4. **新しい方を読む**: アプリを配布し、`full_name` を読む。
5. **消す（contract）**: もう誰も `name` を使わないのを確かめてから、`name` を消す。

**列を消すのは、それを使うアプリが全部いなくなった後**です。**列を足すのは、それを使うアプリを配布する前**です。逆の順にすると、配布の途中で、古いアプリか新しいアプリのどちらかが、ない列を読んでエラーになります。

インデックスは、`CREATE INDEX CONCURRENTLY` で作ります。普通の `CREATE INDEX` は、作り終えるまで表への書き込みを止めます。この課題では、実演していません。

## 6. N+1

【観測】ap の顧客 200 人それぞれの注文の数と合計を、2 つの方法で求めました。`pg_stat_statements` で、文の数を数えています。

| 方法 | 文の数 | 時間 |
|---|---|---|
| 顧客を 1 回取り、200 人それぞれに 1 回ずつ（N+1） | 201 | 41 ms |
| JOIN と GROUP BY で 1 回 | 1 | 15 ms |

- 【環境】この時間は、同じ機械の中の unix ソケットでの値です。
- アプリと DB が別の機械にあれば、往復の時間（例: 0.5 ms）が 201 回かかります。N+1 の差は、ここよりずっと大きくなります【推測（ネットワークの遅延は入れていない）】。
- ORM の「関連を、使うときに読む」（lazy loading）が、N+1 の典型です。

`pg_stat_statements` は、文の形ごとに回数と時間を集めます。「同じ形の文が、異常に多く呼ばれている」ことで、N+1 に気づけます。

## 作る途中で気づいたこと

- **データの作り方の誤り**: 最初の実行では、注文のデータの作り方が `int` の範囲を超え（`i * 7919` が 30 万で 23 億）、注文が 0 行でした。インデックスの (b) とバックアップの確かめが外れ、気づきました。`bigint` で計算するように直しました。
- **`wait` が終わらない**: sh をコンテナの PID 1 で動かしたため、`pg_ctl` が起動した postgres が sh の子になりました。その結果、引数なしの `wait` が postgres の終わりを待ち、終わりませんでした。`docker run --init` と、プロセスを指定する `wait` で直しました（p23 の PID 1 の話と同じ）。
- **バックアップの確かめが弱かった**: 最初の版は、1 つの表の中の送金でした。1 つの表の COPY は 1 つの文なので、それだけで一貫します。これでは、pg_dump が全部の表を 1 つのスナップショットで読むことを示せません。2 つの表の間の送金に変え、表ごとの dump と比べるようにしました。
- **`make test` が失敗を見逃す作りだった**: `| grep` の後の終わりの値は grep のものなので、確かめが外れても成功になる作りでした。`pipefail` を付けて直しました。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| 実行計画 | query plan | クエリを、どの順に、どの方法（全部読む・インデックス）で実行するかの木 |
| 統計 | statistics | 列の値の割合などの要約。プランナーが行の数を見積もるのに使う |
| 錠の待ち行列 | lock queue | 同じものの錠を待つ人の列。強い錠を待つ人の後ろでは、弱い錠も待たされる |
| 直列化の失敗 | serialization failure | 分離のレベルを守るために、DB がトランザクションを止めること（SQLSTATE 40001） |
| expand / contract | expand / contract | 足す → 両方に対応 → 消す の順で、止めずにスキーマを変える方法 |
| N+1 | N+1 queries | 一覧を 1 回取り、各要素に 1 回ずつ問い合わせること |
