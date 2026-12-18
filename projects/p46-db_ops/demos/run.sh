#!/bin/sh
# p46-db_ops の実演（PostgreSQL 17）。postgres:17-alpine のコンテナの中で動かす（Makefile の make demo・make test）。
# 各節の最後に「確かめ」（CHECK）があり、1 つでも外れたら 1 で終わる。
#
#   1. 実行計画: インデックスの有無、インデックスが使われない 3 つの場合、古い統計
#   2. 錠とデッドロック: 待っている間の pg_locks・pg_stat_activity、どちらが止められるか
#   3. 分離のレベル: ロスト更新（READ COMMITTED と REPEATABLE READ）、書き込みスキュー（REPEATABLE READ と SERIALIZABLE）
#   4. バックアップと復元: 書き込みが続く間の pg_dump は一貫している
#   5. スキーマの移行: 錠の待ち行列（ALTER が後ろのクエリを止める）と lock_timeout、表を書き直す ALTER
#   6. N+1: 文の数と時間
set -u
# 主キーの指定は小文字で書く（このリポジトリのコミット前の秘密の検査（git-secrets）が、大文字の書き方を誤って
# 秘密とみなしたため。SQL のキーワードは、大文字・小文字を区別しない）
PGDATA=/tmp/pgdata
export PGUSER=postgres PGDATABASE=lab PGHOST=/tmp
su postgres -c "initdb -D $PGDATA -A trust -U postgres > /dev/null"
# deadlock_timeout 200ms: 錠を待ち始めて、この時間がたったらデッドロックを探す（既定 1 秒。実演を短くする）
su postgres -c "pg_ctl -D $PGDATA -l /tmp/pg.log -w -o \"-k /tmp -c deadlock_timeout=200ms -c shared_preload_libraries=pg_stat_statements\" start" > /dev/null
createdb lab
fail=0
check() { # check <名前> <0 なら OK>
  if [ "$2" = 0 ]; then echo "  CHECK OK   $1"; else echo "  CHECK FAIL $1"; fail=1; fi
}
q() { psql -X -q -v ON_ERROR_STOP=1 "$@"; }
# 実行計画の、ノードの名前の行だけを出す（数の細部は省く）
plan() { psql -X -q -At -c "EXPLAIN (ANALYZE, COSTS OFF, TIMING OFF, SUMMARY OFF) $1" | grep -E "Scan|Join|Aggregate|Sort" | sed 's/^ *//; s/  */ /g'; }
ms() { psql -X -q -At -c "EXPLAIN (ANALYZE, FORMAT JSON) $1" | sed -n 's/.*"Execution Time": \([0-9.]*\).*/\1/p'; }
work=/tmp/work; mkdir -p $work

echo "===== 0. データ（顧客 5 万、注文 30 万）"
q <<'SQL'
CREATE TABLE customers (id int primary key, email text NOT NULL, region text NOT NULL);
INSERT INTO customers SELECT i, 'user' || i || '@example.com', (ARRAY['ap','eu','us'])[1 + i % 3] FROM generate_series(1, 50000) i;
CREATE TABLE orders (id bigserial primary key, customer_id int NOT NULL, status text NOT NULL, amount int NOT NULL, created_at timestamptz NOT NULL);
-- status は 95% が shipped、5% が pending（偏りのある列）
INSERT INTO orders (customer_id, status, amount, created_at)
  SELECT 1 + (i::bigint * 7919) % 50000, CASE WHEN i % 20 = 0 THEN 'pending' ELSE 'shipped' END, i % 1000, now() - i * interval '1 second'
  FROM generate_series(1, 300000) i;
ANALYZE;
SQL
psql -X -At -c "SELECT 'orders: ' || pg_size_pretty(pg_relation_size('orders')) || '、' || count(*) || ' 行' FROM orders"

echo "===== 1. 実行計画"
Q1="SELECT * FROM orders WHERE customer_id = 4242"
echo "--- インデックスなし: $Q1"; plan "$Q1"; t0=$(ms "$Q1"); echo "実行 ${t0} ms"
seq_before=$(plan "$Q1" | grep -c "Seq Scan")
q -c "CREATE INDEX orders_customer_idx ON orders (customer_id)"
echo "--- customer_id にインデックスを作った後"; plan "$Q1"; t1=$(ms "$Q1"); echo "実行 ${t1} ms"
check "インデックスがないと Seq Scan、作ると Index を使う" "$([ "$seq_before" -ge 1 ] && plan "$Q1" | grep -q Index && echo 0 || echo 1)"

echo "--- 使われない (a): 列に計算をかける  WHERE customer_id + 0 = 4242"
plan "SELECT * FROM orders WHERE customer_id + 0 = 4242"
check "(a) 列に計算をかけると、インデックスを使わない" "$(plan "SELECT * FROM orders WHERE customer_id + 0 = 4242" | grep -q 'Seq Scan' && echo 0 || echo 1)"

q -c "CREATE INDEX orders_status_idx ON orders (status)"
echo "--- 使われない (b): 当てはまる行が多すぎる  WHERE status = 'shipped'（95%）と 'pending'（5%）"
echo "[shipped]"; plan "SELECT count(amount) FROM orders WHERE status = 'shipped'"
echo "[pending]"; plan "SELECT count(amount) FROM orders WHERE status = 'pending'"
check "(b) 95% に当たる条件ではインデックスを使わず、5% では使う" "$(plan "SELECT count(amount) FROM orders WHERE status = 'shipped'" | grep -q 'Seq Scan' && plan "SELECT count(amount) FROM orders WHERE status = 'pending'" | grep -q 'Index' && echo 0 || echo 1)"
psql -X -At -c "SELECT '統計: status の値と割合 ' || array_to_string(most_common_vals::text::text[], ',') || ' / ' || array_to_string(most_common_freqs, ',') FROM pg_stats WHERE tablename = 'orders' AND attname = 'status'"

q -c "CREATE INDEX customers_email_idx ON customers (email)"
Q3="SELECT * FROM customers WHERE lower(email) = 'user42@example.com'"
echo "--- 使われない (c): 関数をかける  $Q3（email にインデックスがある）"; plan "$Q3"
no_expr=$(plan "$Q3" | grep -c "Seq Scan")
q -c "CREATE INDEX customers_lower_email_idx ON customers (lower(email))"
echo "--- 式のインデックス lower(email) を作った後"; plan "$Q3"
check "(c) lower(email) は email のインデックスを使えず、式のインデックスなら使う" "$([ "$no_expr" -ge 1 ] && plan "$Q3" | grep -q 'customers_lower_email_idx' && echo 0 || echo 1)"

echo "--- 古い統計: 統計を取った後に、偏った行を大量に入れる（自動の ANALYZE は止めておく）"
q <<'SQL'
CREATE TABLE events (id serial primary key, kind text NOT NULL) WITH (autovacuum_enabled = false);
INSERT INTO events (kind) SELECT 'click' FROM generate_series(1, 1000);
ANALYZE events;
INSERT INTO events (kind) SELECT 'view' FROM generate_series(1, 200000);
SQL
est() { psql -X -At -c "EXPLAIN (ANALYZE, TIMING OFF, SUMMARY OFF) SELECT * FROM events WHERE kind = 'view'" | head -1 | sed -E 's/.*rows=([0-9]+).*actual rows=([0-9]+).*/見積もり \1 行、実際 \2 行/'; }
echo "ANALYZE の前: $(est)"
before=$(est)
q -c "ANALYZE events"
echo "ANALYZE の後: $(est)"
check "古い統計では見積もりが大きく外れ、ANALYZE で直る" "$(echo "$before" | grep -q '見積もり 1 行\|見積もり [0-9] 行\|見積もり [0-9][0-9] 行' && est | grep -q '見積もり 2[0-9][0-9][0-9][0-9][0-9] 行\|見積もり 19[0-9][0-9][0-9][0-9] 行' && echo 0 || echo 1)"

echo "===== 2. 錠とデッドロック（A は 1 → 2、B は 2 → 1 の順に行を更新する）"
q -c "CREATE TABLE accounts (id int primary key, balance int NOT NULL); INSERT INTO accounts VALUES (1, 100), (2, 100);"
psql -X -q -c "SET application_name = 'A'; BEGIN; UPDATE accounts SET balance = balance - 10 WHERE id = 1; SELECT pg_sleep(1); UPDATE accounts SET balance = balance + 10 WHERE id = 2; COMMIT;" > $work/a.out 2>&1 &
pa=$!
psql -X -q -c "SET application_name = 'B'; SELECT pg_sleep(0.3); BEGIN; UPDATE accounts SET balance = balance - 5 WHERE id = 2; SELECT pg_sleep(1); UPDATE accounts SET balance = balance + 5 WHERE id = 1; COMMIT;" > $work/b.out 2>&1 &
pb=$!
sleep 1.15
echo "--- 1.15 秒: A は B の錠を待っている（pg_stat_activity と pg_blocking_pids）"
psql -X -c "SELECT application_name AS who, state, wait_event_type, wait_event, pg_blocking_pids(pid) AS blocked_by, left(query, 60) AS query FROM pg_stat_activity WHERE application_name IN ('A','B') ORDER BY 1"
psql -X -c "SELECT a.application_name AS who, l.locktype, l.mode, l.granted FROM pg_locks l JOIN pg_stat_activity a USING (pid) WHERE a.application_name IN ('A','B') AND l.locktype IN ('transactionid','tuple') ORDER BY 1, l.granted DESC"
wait $pa; wait $pb
echo "--- A の出力"; cat $work/a.out
echo "--- B の出力"; cat $work/b.out
psql -X -At -c "SELECT '結果: ' || string_agg(id || '=' || balance, ', ' ORDER BY id) FROM accounts"
balances=$(psql -X -At -c "SELECT string_agg(balance::text, ',' ORDER BY id) FROM accounts")
check "デッドロックを見つけ、後から待った B だけを止める（A は commit）" "$(grep -q 'deadlock detected' $work/b.out && ! grep -q ERROR $work/a.out && [ "$balances" = '90,110' ] && echo 0 || echo 1)"
grep -h "deadlock" /tmp/pg.log | head -3 | sed 's/^/ログ: /'

echo "===== 3. 分離のレベル"
lost_update() { # lost_update <レベル>: A と B が、balance を読んでから、アプリの側で 10 を足して書き戻す
  q -c "UPDATE accounts SET balance = 100 WHERE id = 1"
  psql -X -q -v ON_ERROR_STOP=1 > $work/la.out 2>&1 <<SQL &
BEGIN ISOLATION LEVEL $1;
SELECT balance AS b FROM accounts WHERE id = 1 \gset
SELECT pg_sleep(0.5);
UPDATE accounts SET balance = :b + 10 WHERE id = 1;
COMMIT;
SQL
  p1=$!
  psql -X -q -v ON_ERROR_STOP=1 > $work/lb.out 2>&1 <<SQL &
SELECT pg_sleep(0.2);
BEGIN ISOLATION LEVEL $1;
SELECT balance AS b FROM accounts WHERE id = 1 \gset
SELECT pg_sleep(0.6);
UPDATE accounts SET balance = :b + 10 WHERE id = 1;
COMMIT;
SQL
  p2=$!
  wait $p1 $p2
  echo "[$1] 最後の balance: $(psql -X -At -c 'SELECT balance FROM accounts WHERE id = 1')（100 に 2 回 10 を足した）、B: $(grep -o 'ERROR.*' $work/lb.out || echo 'commit')"
}
lost_update "READ COMMITTED"
rc_balance=$(psql -X -At -c 'SELECT balance FROM accounts WHERE id = 1')
lost_update "REPEATABLE READ"
check "READ COMMITTED では片方の更新が消え（110）、REPEATABLE READ では後の B が直列化の失敗で止まる" "$([ "$rc_balance" = 110 ] && grep -q 'could not serialize access due to concurrent update' $work/lb.out && echo 0 || echo 1)"
echo "--- 参考: UPDATE の中で足す（balance = balance + 10）なら READ COMMITTED でも消えない"
q -c "UPDATE accounts SET balance = 100 WHERE id = 1"
psql -X -q -c "BEGIN; UPDATE accounts SET balance = balance + 10 WHERE id = 1; SELECT pg_sleep(0.5); COMMIT;" > /dev/null &
p1=$!
psql -X -q -c "SELECT pg_sleep(0.2); UPDATE accounts SET balance = balance + 10 WHERE id = 1;" > /dev/null &
p2=$!
wait $p1 $p2
atomic=$(psql -X -At -c 'SELECT balance FROM accounts WHERE id = 1')
echo "最後の balance: $atomic（B の UPDATE は A の commit を待ち、commit された新しい値に足す）"
check "UPDATE の中で足せば 120" "$([ "$atomic" = 120 ] && echo 0 || echo 1)"

write_skew() { # write_skew <レベル>: 当番 2 人が、同時に「もう 1 人いるから休む」
  q -c "DROP TABLE IF EXISTS doctors; CREATE TABLE doctors (name text primary key, on_call bool NOT NULL); INSERT INTO doctors VALUES ('alice', true), ('bob', true);"
  pids=""
  for me in alice bob; do
    psql -X -q -v ON_ERROR_STOP=1 > $work/ws-$me.out 2>&1 <<SQL &
BEGIN ISOLATION LEVEL $1;
SELECT count(*) AS n FROM doctors WHERE on_call \gset
SELECT pg_sleep(0.4);
UPDATE doctors SET on_call = false WHERE name = '$me' AND :n >= 2;
COMMIT;
SQL
    pids="$pids $!"
  done
  wait $pids
  echo "[$1] 当番: $(psql -X -At -c 'SELECT count(*) FROM doctors WHERE on_call') 人、alice: $(grep -o 'ERROR.*' $work/ws-alice.out || echo commit)、bob: $(grep -o 'ERROR.*' $work/ws-bob.out || echo commit)"
}
write_skew "REPEATABLE READ"
rr_on_call=$(psql -X -At -c 'SELECT count(*) FROM doctors WHERE on_call')
write_skew "SERIALIZABLE"
ser_on_call=$(psql -X -At -c 'SELECT count(*) FROM doctors WHERE on_call')
check "REPEATABLE READ（スナップショット分離）では当番 0 人、SERIALIZABLE（SSI）では片方が止まり 1 人" "$([ "$rr_on_call" = 0 ] && [ "$ser_on_call" = 1 ] && cat $work/ws-*.out | grep -q 'could not serialize access due to read/write dependencies' && echo 0 || echo 1)"

echo "===== 4. バックアップと復元（2 つの表の間の送金が続く間に pg_dump する）"
q <<'SQL'
CREATE TABLE bank (id int primary key, balance int NOT NULL);
INSERT INTO bank SELECT i, 1000 FROM generate_series(1, 100) i;
CREATE TABLE vault (id int primary key, balance int NOT NULL);
INSERT INTO vault VALUES (1, 0);
SQL
# 送金: 1 つのトランザクションで、bank の口座から引き、vault に足す（bank と vault の合計は、いつも 100000）
transfer_loop() {
  i=0
  while [ $i -lt "$1" ]; do
    a=$((i % 100 + 1))
    psql -X -q -c "BEGIN; UPDATE bank SET balance = balance - 1 WHERE id = $a; UPDATE vault SET balance = balance + 1 WHERE id = 1; COMMIT;" > /dev/null 2>&1
    i=$((i + 1))
  done
}
total() { psql -X -At -d "$1" -c "SELECT (SELECT sum(balance) FROM bank) + (SELECT sum(balance) FROM vault)"; }
transfer_loop 600 &
pw=$!
sleep 0.3
# (1) データベース全体を 1 回の pg_dump で（pg_dump は、全部の表を 1 つのスナップショットで読む）
pg_dump -Fc -f $work/lab.dump lab
# (2) 表ごとに、別々の pg_dump で（2 つの dump の間にも送金が進む）
pg_dump -Fc -t bank -f $work/bank.dump lab
sleep 0.2
pg_dump -Fc -t vault -f $work/vault.dump lab
wait $pw
echo "dump の大きさ: $(du -k $work/lab.dump | cut -f1) KiB"
createdb lab_restore
pg_restore -d lab_restore $work/lab.dump
createdb lab_split
pg_restore -d lab_split $work/bank.dump
pg_restore -d lab_split $work/vault.dump
whole=$(total lab_restore); split=$(total lab_split)
restored_orders=$(psql -X -At -d lab_restore -c "SELECT count(*) FROM orders")
echo "1 回の dump を戻した bank + vault: $whole、表ごとの dump を戻した bank + vault: $split（どちらも本当は 100000）"
echo "1 回の dump を戻した orders: $restored_orders 行"
psql -X -At -d lab_restore -c "SELECT '戻したインデックス: ' || string_agg(indexname, ', ' ORDER BY indexname) FROM pg_indexes WHERE tablename = 'orders'"
check "1 回の pg_dump は表をまたいで一貫している（100000）、行も戻る" "$([ "$whole" = 100000 ] && [ "$restored_orders" = 300000 ] && echo 0 || echo 1)"
check "表ごとの別々の dump は、その間の送金の分だけ合わない" "$([ "$split" != 100000 ] && echo 0 || echo 1)"

echo "===== 5. スキーマの移行"
echo "--- 錠の待ち行列: A が orders を読むトランザクションを開いたまま（2 秒）、B が ALTER TABLE、C が普通の SELECT"
queue() { # queue <B の前に足す SET>
  psql -X -q -c "BEGIN; SELECT id FROM orders LIMIT 1; SELECT pg_sleep(2); COMMIT;" > /dev/null &
  p1=$!
  psql -X -q -c "SELECT pg_sleep(0.3); $1 ALTER TABLE orders ADD COLUMN IF NOT EXISTS note text;" > $work/alter.out 2>&1 &
  p2=$!
  psql -X -q -At > $work/c.out 2>&1 <<'SQL' &
SELECT pg_sleep(0.6);
SELECT clock_timestamp() AS t0 \gset
SELECT count(*) FROM orders WHERE id = 1;
SELECT round(extract(epoch FROM clock_timestamp() - :'t0') * 1000) AS ms;
SQL
  p3=$!
  wait $p1 $p2 $p3
  q -c "ALTER TABLE orders DROP COLUMN IF EXISTS note" > /dev/null
}
queue ""
unsafe_ms=$(tail -1 $work/c.out)
echo "lock_timeout なし: C の SELECT は ${unsafe_ms} ms 待った（B の ALTER が A を待ち、C は B の後ろに並ぶ）"
queue "SET lock_timeout = '100ms';"
safe_ms=$(tail -1 $work/c.out)
echo "lock_timeout 100ms: B は $(grep -o 'ERROR.*' $work/alter.out)、C の SELECT は ${safe_ms} ms"
check "lock_timeout なしでは普通の SELECT が 1 秒以上止まり、あれば ALTER があきらめて SELECT は止まらない" "$([ "$unsafe_ms" -ge 1000 ] && [ "$safe_ms" -lt 500 ] && grep -q 'lock timeout' $work/alter.out && echo 0 || echo 1)"

echo "--- 列を足す ALTER: 表を書き直すか（relfilenode が変われば、表のファイルを作り直した）"
rel() { psql -X -At -c "SELECT pg_relation_filenode('orders')"; }
timed() { psql -X -q -At <<SQL
SELECT clock_timestamp() AS t0 \gset
$1
SELECT round(extract(epoch FROM clock_timestamp() - :'t0') * 1000);
SQL
}
r0=$(rel); t_const=$(timed "ALTER TABLE orders ADD COLUMN flag int NOT NULL DEFAULT 0;"); r1=$(rel)
t_vol=$(timed "ALTER TABLE orders ADD COLUMN noise float8 NOT NULL DEFAULT random();"); r2=$(rel)
echo "DEFAULT 0（定数）: ${t_const} ms、ファイル $r0 → $r1"
echo "DEFAULT random()（呼ぶたびに違う）: ${t_vol} ms、ファイル $r1 → $r2"
check "定数の DEFAULT は書き直さず、random() は 30 万行を書き直す" "$([ "$r0" = "$r1" ] && [ "$r1" != "$r2" ] && echo 0 || echo 1)"

echo "===== 6. N+1（ap の顧客 200 人それぞれの注文の数と合計）"
psql -X -At -c "SELECT id FROM customers WHERE region = 'ap' ORDER BY id LIMIT 200" > $work/ids
{ echo "SELECT id FROM customers WHERE region = 'ap' ORDER BY id LIMIT 200;"
  while read -r id; do echo "SELECT count(*), sum(amount) FROM orders WHERE customer_id = $id;"; done < $work/ids; } > $work/nplus1.sql
JOIN="SELECT c.id, count(o.id), sum(o.amount) FROM (SELECT id FROM customers WHERE region = 'ap' ORDER BY id LIMIT 200) c LEFT JOIN orders o ON o.customer_id = c.id GROUP BY c.id;"
run_counted() { # run_counted <ファイル> → "文の数 時間ms"
  psql -X -q -c "SELECT pg_stat_statements_reset()" > /dev/null
  s=$(psql -X -q -At -c "SELECT extract(epoch FROM clock_timestamp())")
  psql -X -q -f "$1" > /dev/null
  e=$(psql -X -q -At -c "SELECT extract(epoch FROM clock_timestamp())")
  n=$(psql -X -At -c "SELECT sum(calls) FROM pg_stat_statements WHERE query NOT LIKE '%pg_stat_statements%' AND query NOT LIKE '%clock_timestamp%'")
  echo "$n $(echo "$s $e" | awk '{printf "%.0f", ($2 - $1) * 1000}')"
}
q -c "CREATE EXTENSION pg_stat_statements" > /dev/null
echo "$JOIN" > $work/join.sql
set -- $(run_counted $work/nplus1.sql); n1=$1; t1=$2
set -- $(run_counted $work/join.sql); n2=$1; t2=$2
echo "N+1: 文 $n1 回、${t1} ms ／ JOIN: 文 $n2 回、${t2} ms（1 つの接続、同じ機械の中の unix ソケット）"
check "N+1 は文が 201 回、JOIN は 1 回" "$([ "$n1" = 201 ] && [ "$n2" = 1 ] && echo 0 || echo 1)"

echo "====="
[ "$fail" = 0 ] && echo "p46-db_ops: all checks passed" || echo "p46-db_ops: SOME CHECKS FAILED"
exit $fail
