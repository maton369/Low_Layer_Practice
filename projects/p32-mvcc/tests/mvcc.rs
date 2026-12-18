// p32-mvcc のテスト（cargo test）。
//   1. スナップショット: begin の後の commit は見えない。自分の書き込みは見える。abort は残らない
//   2. 異常の再現: ロスト更新（LastWriterWins で起き、Snapshot で防ぐ）、書き込みスキュー（Snapshot で起き、Serializable で防ぐ）
//   3. 並行: 8 スレッドの送金で、合計が変わらない。並行して読む人は、いつも合計が同じスナップショットを見る
//   4. WAL: 開き直し、切れた末尾、fsync しないで電源が落ちると commit が消える
//   5. 古い版の掃除: 動いているトランザクションが読む版は消さない

use std::fs;
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};

use mvcc::{Db, Error, Level, Options};

fn tempfile(name: &str) -> PathBuf {
    let p = std::env::temp_dir().join(format!("p32-{}-{name}.wal", std::process::id()));
    let _ = fs::remove_file(&p);
    p
}

fn open(name: &str, sync: bool) -> Db {
    Db::open(tempfile(name), Options { sync }).unwrap().0
}

fn num(v: Option<Vec<u8>>) -> i64 {
    v.map_or(0, |b| String::from_utf8(b).unwrap().parse().unwrap())
}

fn set(db: &Db, key: &str, n: i64) {
    let mut t = db.begin(Level::Snapshot);
    t.put(key.as_bytes(), n.to_string().as_bytes());
    t.commit().unwrap();
}

#[test]
fn snapshot_reads_and_own_writes() {
    let db = open("snap", false);
    set(&db, "x", 1);
    let mut t1 = db.begin(Level::Snapshot);
    set(&db, "x", 2); // t1 の begin の後に commit
    assert_eq!(num(t1.get(b"x")), 1, "t1 は begin のときの値を読み続ける");
    let mut t3 = db.begin(Level::Snapshot);
    assert_eq!(num(t3.get(b"x")), 2, "後から begin した t3 は新しい値");
    t1.put(b"y", b"5");
    assert_eq!(num(t1.get(b"y")), 5, "自分の書き込みは見える");
    assert_eq!(
        t3.get(b"y"),
        None,
        "commit 前の書き込みは、ほかから見えない"
    );
    t1.abort();
    let mut t4 = db.begin(Level::Snapshot);
    assert_eq!(t4.get(b"y"), None, "abort した書き込みは残らない");
    let mut t5 = db.begin(Level::Snapshot);
    t5.delete(b"x");
    t5.commit().unwrap();
    assert_eq!(db.begin(Level::Snapshot).get(b"x"), None, "削除");
    assert_eq!(
        num(t4.get(b"x")),
        2,
        "削除の前に begin した t4 には、まだ見える"
    );
}

/// 2 つのトランザクションが同じ x を読み、それぞれ 10 を足して書く
fn lost_update(level: Level) -> (Result<u64, String>, Result<u64, String>, i64) {
    let db = open(&format!("lost-{level:?}"), false);
    set(&db, "x", 100);
    let mut a = db.begin(level);
    let mut b = db.begin(level);
    let xa = num(a.get(b"x"));
    let xb = num(b.get(b"x"));
    a.put(b"x", (xa + 10).to_string().as_bytes());
    b.put(b"x", (xb + 10).to_string().as_bytes());
    let ra = a.commit().map_err(|e| format!("{e:?}"));
    let rb = b.commit().map_err(|e| format!("{e:?}"));
    let x = num(db.begin(level).get(b"x"));
    (ra, rb, x)
}

#[test]
fn lost_update_happens_without_conflict_checks_and_is_prevented_by_snapshot() {
    let (ra, rb, x) = lost_update(Level::LastWriterWins);
    assert!(ra.is_ok() && rb.is_ok());
    assert_eq!(x, 110, "2 回足したのに 110（片方の更新が失われた）");
    for level in [Level::Snapshot, Level::Serializable] {
        let (ra, rb, x) = lost_update(level);
        assert!(ra.is_ok(), "{level:?}");
        assert!(
            rb.unwrap_err().contains("Conflict"),
            "{level:?}: 後から commit した方は abort"
        );
        assert_eq!(x, 110, "{level:?}: abort した方は、やり直せばよい");
    }
}

/// 当番の医師 2 人（x と y）。「少なくとも 1 人は当番」を守るつもりで、2 人が同時に「相手がいるから休む」
fn write_skew(level: Level) -> (bool, bool, i64) {
    let db = open(&format!("skew-{level:?}"), false);
    set(&db, "x", 1);
    set(&db, "y", 1);
    let mut a = db.begin(level);
    let mut b = db.begin(level);
    let ok_a = num(a.get(b"x")) + num(a.get(b"y")) >= 2;
    let ok_b = num(b.get(b"x")) + num(b.get(b"y")) >= 2;
    assert!(ok_a && ok_b, "どちらも、2 人いるのを見た");
    a.put(b"x", b"0"); // a は x だけを書く
    b.put(b"y", b"0"); // b は y だけを書く（書くキーが違うので、書き込みの衝突はない）
    let ca = a.commit().is_ok();
    let cb = b.commit().is_ok();
    let mut t = db.begin(level);
    (ca, cb, num(t.get(b"x")) + num(t.get(b"y")))
}

#[test]
fn write_skew_happens_under_snapshot_and_is_prevented_by_serializable() {
    let (ca, cb, on_call) = write_skew(Level::Snapshot);
    assert!(ca && cb, "Snapshot では、どちらも commit できる");
    assert_eq!(
        on_call, 0,
        "当番が 0 人（どちらのトランザクションも、単独なら守っていた決まりが崩れた）"
    );
    let (ca, cb, on_call) = write_skew(Level::Serializable);
    assert!(
        ca && !cb,
        "Serializable では、b が読んだ x を a が書いたので、b は abort"
    );
    assert_eq!(on_call, 1);
}

#[test]
fn concurrent_transfers_keep_total_and_readers_see_consistent_snapshots() {
    const ACCOUNTS: usize = 10;
    let db = open("bank", false);
    for i in 0..ACCOUNTS {
        set(&db, &format!("acct{i}"), 1000);
    }
    let stop = AtomicBool::new(false);
    let aborts = AtomicU64::new(0);
    let bad_reads = AtomicU64::new(0);
    std::thread::scope(|s| {
        // 読む人: 全部の口座の合計を、スナップショットで読み続ける（送金の途中の状態を見ないか）
        s.spawn(|| {
            while !stop.load(Ordering::Relaxed) {
                let mut t = db.begin(Level::Snapshot);
                let total: i64 = (0..ACCOUNTS)
                    .map(|i| num(t.get(format!("acct{i}").as_bytes())))
                    .sum();
                if total != 10_000 {
                    bad_reads.fetch_add(1, Ordering::Relaxed);
                }
            }
        });
        let workers: Vec<_> = (0..8u64)
            .map(|w| {
                let (db, aborts) = (&db, &aborts);
                s.spawn(move || {
                    let mut rng = w * 7919 + 1;
                    for _ in 0..300 {
                        rng = rng
                            .wrapping_mul(6364136223846793005)
                            .wrapping_add(1442695040888963407);
                        let from = (rng >> 33) as usize % ACCOUNTS;
                        let to = (from + 1 + (rng >> 40) as usize % (ACCOUNTS - 1)) % ACCOUNTS;
                        // 衝突したら、やり直す
                        loop {
                            let mut t = db.begin(Level::Snapshot);
                            let (kf, kt) = (format!("acct{from}"), format!("acct{to}"));
                            let a = num(t.get(kf.as_bytes()));
                            let b = num(t.get(kt.as_bytes()));
                            t.put(kf.as_bytes(), (a - 7).to_string().as_bytes());
                            t.put(kt.as_bytes(), (b + 7).to_string().as_bytes());
                            match t.commit() {
                                Ok(_) => break,
                                Err(Error::Conflict { .. }) => {
                                    aborts.fetch_add(1, Ordering::Relaxed);
                                }
                                Err(e) => panic!("{e:?}"),
                            }
                        }
                    }
                })
            })
            .collect();
        for w in workers {
            w.join().unwrap();
        }
        stop.store(true, Ordering::Relaxed);
    });
    let mut t = db.begin(Level::Snapshot);
    let total: i64 = (0..ACCOUNTS)
        .map(|i| num(t.get(format!("acct{i}").as_bytes())))
        .sum();
    assert_eq!(total, 10_000, "送金の後も合計は同じ");
    assert_eq!(
        bad_reads.load(Ordering::Relaxed),
        0,
        "読む人は、送金の途中を見なかった"
    );
    println!(
        "（衝突してやり直した回数: {}）",
        aborts.load(Ordering::Relaxed)
    );
}

#[test]
fn wal_reopen_and_torn_tail() {
    let path = tempfile("reopen");
    {
        let (db, _) = Db::open(&path, Options { sync: true }).unwrap();
        set(&db, "a", 1);
        set(&db, "b", 2);
        set(&db, "a", 3);
        let mut t = db.begin(Level::Snapshot);
        t.delete(b"b");
        t.commit().unwrap();
    }
    let full = fs::read(&path).unwrap();
    {
        let (db, rec) = Db::open(&path, Options { sync: true }).unwrap();
        assert_eq!((rec.commits, rec.truncated_bytes), (4, 0));
        let mut t = db.begin(Level::Snapshot);
        assert_eq!((num(t.get(b"a")), t.get(b"b")), (3, None));
    }
    // 最後のレコード（b の削除）を、全部の長さで切る
    let (_, last_len) = {
        let mut off = 0;
        let mut last = 0;
        while let Some((_, used)) = full.get(off..).and_then(mvcc::wal::decode) {
            last = used;
            off += used;
        }
        (off, last)
    };
    for cut in 1..last_len {
        let p = tempfile("torn");
        fs::write(&p, full.get(..full.len() - cut).unwrap()).unwrap();
        let (db, rec) = Db::open(&p, Options { sync: true }).unwrap();
        assert_eq!(
            (rec.commits, rec.truncated_bytes),
            (3, (last_len - cut) as u64),
            "cut {cut}"
        );
        assert_eq!(
            num(db.begin(Level::Snapshot).get(b"b")),
            2,
            "切れた削除は、なかったことになる"
        );
        set(&db, "c", 9); // 切り捨てた後に書き足す
        drop(db);
        let (db, rec) = Db::open(&p, Options { sync: true }).unwrap();
        assert_eq!((rec.commits, rec.truncated_bytes), (4, 0), "cut {cut}");
        assert_eq!(num(db.begin(Level::Snapshot).get(b"c")), 9);
    }
}

#[test]
fn commit_without_fsync_is_lost_on_power_loss() {
    for sync in [true, false] {
        let path = tempfile(&format!("power-{sync}"));
        let (db, _) = Db::open(&path, Options { sync }).unwrap();
        set(&db, "x", 1);
        set(&db, "x", 2); // commit は Ok を返した
        db.simulate_power_loss().unwrap();
        let (db, rec) = Db::open(&path, Options { sync }).unwrap();
        let x = db.begin(Level::Snapshot).get(b"x");
        if sync {
            assert_eq!(
                (rec.commits, num(x)),
                (2, 2),
                "fsync してから Ok を返したので、残る"
            );
        } else {
            assert_eq!(
                (rec.commits, x),
                (0, None),
                "fsync せずに Ok を返した commit は、電源が落ちると消える"
            );
        }
    }
}

#[test]
fn gc_keeps_versions_visible_to_active_transactions() {
    let db = open("gc", false);
    set(&db, "x", 1);
    set(&db, "x", 2);
    let mut old = db.begin(Level::Snapshot); // x = 2 を読むスナップショット
    set(&db, "x", 3);
    set(&db, "x", 4);
    set(&db, "y", 1);
    let mut t = db.begin(Level::Snapshot);
    t.delete(b"y");
    t.commit().unwrap();
    assert_eq!(db.version_count(), 6);
    let removed = db.gc();
    assert_eq!(
        removed, 1,
        "x = 1 だけを消す（old が x = 2 を読むので、2・3・4 は残す。y も old より後）"
    );
    assert_eq!(num(old.get(b"x")), 2);
    old.abort();
    let removed = db.gc();
    assert_eq!(
        removed, 4,
        "動くトランザクションがなくなった: x の 2・3 と、y の 2 つ（削除で終わったキーごと）"
    );
    assert_eq!(db.version_count(), 1);
    assert_eq!(num(db.begin(Level::Snapshot).get(b"x")), 4);
}
