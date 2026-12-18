// docs/mvcc_basics.md の観測。実行: cargo run --release --example observe（examples/run_observe.sh から）
//   1. 1 つのカウンターを 8 スレッドで足す（レベルごと）
//   2. 書き込みスキューの起きる割合（2 スレッドで 1000 回）
//   3. commit の速さ（fsync あり・なし）
//   4. commit が fsync している間の、読みの待ち時間
//   5. 長く動くトランザクションがあると、古い版が消せない

use std::sync::Barrier;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::time::{Duration, Instant};

use mvcc::{Db, Error, Level, Options};

fn db(name: &str, sync: bool) -> Db {
    let p = std::env::temp_dir().join(format!("p32-observe-{}-{name}.wal", std::process::id()));
    let _ = std::fs::remove_file(&p);
    Db::open(p, Options { sync }).unwrap().0
}

fn num(v: Option<Vec<u8>>) -> i64 {
    v.map_or(0, |b| String::from_utf8(b).unwrap().parse().unwrap())
}

fn main() {
    println!("===== 1. カウンターを 8 スレッド × 500 回足す（衝突したらやり直す）");
    for level in [Level::LastWriterWins, Level::Snapshot, Level::Serializable] {
        let d = db(&format!("counter-{level:?}"), false);
        let aborts = AtomicU64::new(0);
        std::thread::scope(|s| {
            for _ in 0..8 {
                s.spawn(|| {
                    for _ in 0..500 {
                        loop {
                            let mut t = d.begin(level);
                            let v = num(t.get(b"c"));
                            t.put(b"c", (v + 1).to_string().as_bytes());
                            match t.commit() {
                                Ok(_) => break,
                                Err(Error::Conflict { .. }) => {
                                    aborts.fetch_add(1, Ordering::Relaxed);
                                }
                                Err(e) => panic!("{e:?}"),
                            }
                        }
                    }
                });
            }
        });
        let v = num(d.begin(level).get(b"c"));
        println!(
            "{level:?}: 最後の値 {v}（期待 4000）、衝突でやり直した回数 {}",
            aborts.load(Ordering::Relaxed)
        );
    }

    println!("===== 2. 書き込みスキュー（当番 2 人が同時に休む）を 2 スレッドで 1000 回");
    for level in [Level::Snapshot, Level::Serializable] {
        let mut broken = 0;
        let mut aborted = 0;
        for _ in 0..1000 {
            let d = db(&format!("skew-{level:?}"), false);
            for k in [b"x", b"y"] {
                let mut t = d.begin(level);
                t.put(k, b"1");
                t.commit().unwrap();
            }
            let barrier = Barrier::new(2);
            let results: Vec<bool> = std::thread::scope(|s| {
                let hs: Vec<_> = [b"x", b"y"]
                    .into_iter()
                    .map(|mine| {
                        let (d, barrier) = (&d, &barrier);
                        s.spawn(move || {
                            let mut t = d.begin(level);
                            let both = num(t.get(b"x")) + num(t.get(b"y")) >= 2;
                            barrier.wait(); // 両方が読み終わってから書く（重なりを起こしやすくする）
                            if both {
                                t.put(mine, b"0");
                            }
                            t.commit().is_ok()
                        })
                    })
                    .collect();
                hs.into_iter().map(|h| h.join().unwrap()).collect()
            });
            aborted += results.iter().filter(|ok| !**ok).count();
            let mut t = d.begin(level);
            if num(t.get(b"x")) + num(t.get(b"y")) == 0 {
                broken += 1;
            }
        }
        println!("{level:?}: 当番が 0 人になった回 {broken} / 1000、abort した数 {aborted}");
    }

    println!("===== 3. commit の速さ（1 スレッド、1 キーの書き込み 2000 回）");
    for sync in [true, false] {
        let d = db(&format!("speed-{sync}"), sync);
        let start = Instant::now();
        for i in 0..2000u32 {
            let mut t = d.begin(Level::Snapshot);
            t.put(&(i % 100).to_le_bytes(), b"value");
            t.commit().unwrap();
        }
        let secs = start.elapsed().as_secs_f64();
        println!(
            "fsync {}: {:.0} commit/秒",
            if sync { "あり" } else { "なし" },
            2000.0 / secs
        );
    }

    println!("===== 4. commit（fsync あり、4 スレッド）が続く間の、読みの待ち時間");
    let d = db("latency", true);
    let stop = AtomicBool::new(false);
    let (mut reads, mut commits) = (Vec::new(), Vec::new());
    std::thread::scope(|s| {
        let committers: Vec<_> = (0..4u32)
            .map(|w| {
                let (d, stop) = (&d, &stop);
                s.spawn(move || {
                    let mut lat = Vec::new();
                    let mut i = 0u32;
                    while !stop.load(Ordering::Relaxed) {
                        let t0 = Instant::now();
                        let mut t = d.begin(Level::Snapshot);
                        t.put(&(w * 1000 + i % 1000).to_le_bytes(), b"v");
                        let _ = t.commit();
                        lat.push(t0.elapsed());
                        i += 1;
                    }
                    lat
                })
            })
            .collect();
        let reader = s.spawn(|| {
            let mut lat = Vec::new();
            let end = Instant::now() + Duration::from_secs(2);
            let mut i = 0u32;
            while Instant::now() < end {
                let t0 = Instant::now();
                let mut t = d.begin(Level::Snapshot);
                t.get(&(i % 4000).to_le_bytes());
                t.commit().unwrap();
                lat.push(t0.elapsed());
                i += 1;
            }
            lat
        });
        reads = reader.join().unwrap();
        stop.store(true, Ordering::Relaxed);
        for c in committers {
            commits.extend(c.join().unwrap());
        }
    });
    let show = |name: &str, v: &mut Vec<Duration>| {
        v.sort();
        let p = |q: f64| v[((v.len() as f64 * q) as usize).min(v.len() - 1)];
        println!(
            "{name}: {} 回、中央 {:?}、99% {:?}、最大 {:?}",
            v.len(),
            p(0.5),
            p(0.99),
            v[v.len() - 1]
        );
    };
    show("読み（begin + get）", &mut reads);
    show("commit（fsync 込み）", &mut commits);

    println!(
        "===== 5. 長く動くトランザクションがあると、古い版を消せない（100 キーを 100 回ずつ書く）"
    );
    let d = db("gc", false);
    let long = d.begin(Level::Snapshot);
    for round in 0..100u32 {
        for k in 0..100u32 {
            let mut t = d.begin(Level::Snapshot);
            t.put(&k.to_le_bytes(), &round.to_le_bytes());
            t.commit().unwrap();
        }
    }
    println!(
        "版の数 {}、長いトランザクションがある間の gc で消せた数 {}",
        d.version_count(),
        d.gc()
    );
    drop(long);
    println!(
        "長いトランザクションを終えた後の gc で消せた数 {}、残った版 {}",
        d.gc(),
        d.version_count()
    );
}
