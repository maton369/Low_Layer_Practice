// p30-kv_log のテスト（cargo test）。kill -9 で止めるテストは tests/run_tests.sh。
//   1. CRC とレコードの形: どこで切れても、どの 1 ビットが壊れても、正しく読めたことにならない
//   2. Store: put・get・delete、開き直し、セグメントの切り替え
//   3. 復旧: 最後のレコードを全部の長さで切る、壊す。古いセグメントの壊れは誤り
//   4. 圧縮: 大きさが減る、値が残る、途中で止まっても開き直せば正しい（削除したキーが生き返らない）

use std::fs;
use std::path::{Path, PathBuf};

use kvlog::record::{self, DecodeError};
use kvlog::{CrashPoint, Error, Options, Store, crc32};

/// テストごとの空のディレクトリ
fn tempdir(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("kvlog-test-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn quick() -> Options {
    Options {
        sync: false,
        ..Options::default()
    } // テストは速さのため fsync しない（耐久性は、ここでは見ない）
}

fn segments(dir: &Path) -> Vec<PathBuf> {
    let mut v: Vec<PathBuf> = fs::read_dir(dir)
        .unwrap()
        .map(|e| e.unwrap().path())
        .collect();
    v.sort();
    v
}

#[test]
fn crc32_known_values() {
    assert_eq!(crc32::crc32(b"123456789"), 0xCBF4_3926);
    assert_eq!(crc32::crc32(b""), 0);
    assert_eq!(crc32::update(crc32::crc32(b"1234"), b"56789"), 0xCBF4_3926);
}

#[test]
fn record_detects_every_cut_and_every_bit_flip() {
    let rec = record::encode(b"key", Some(b"value")).unwrap();
    assert_eq!(rec.len(), 12 + 3 + 5);
    let (r, used) = record::decode(&rec).unwrap();
    assert_eq!(
        (r.key.as_slice(), r.value.as_deref(), used),
        (&b"key"[..], Some(&b"value"[..]), rec.len())
    );
    let tomb = record::encode(b"key", None).unwrap();
    assert_eq!(record::decode(&tomb).unwrap().0.value, None);
    // どこで切れても Incomplete
    for cut in 0..rec.len() {
        assert_eq!(
            record::decode(rec.get(..cut).unwrap()).unwrap_err(),
            DecodeError::Incomplete,
            "cut {cut}"
        );
    }
    // どの 1 ビットを反転しても、正しく読めたことにはならない（CRC は 1 ビットの誤りを必ず見つける）
    for i in 0..rec.len() * 8 {
        let mut bad = rec.clone();
        if let Some(b) = bad.get_mut(i / 8) {
            *b ^= 1 << (i % 8);
        }
        assert!(record::decode(&bad).is_err(), "bit {i}");
    }
}

#[test]
fn put_get_delete_and_reopen() {
    let dir = tempdir("basic");
    {
        let mut s = Store::open(&dir, quick()).unwrap();
        s.put(b"a", b"1").unwrap();
        s.put(b"b", b"2").unwrap();
        s.put(b"a", b"3").unwrap(); // 上書き
        s.delete(b"b").unwrap();
        assert_eq!(s.get(b"a").unwrap().as_deref(), Some(&b"3"[..]));
        assert_eq!(s.get(b"b").unwrap(), None);
        assert_eq!(s.len(), 1);
    }
    let s = Store::open(&dir, quick()).unwrap();
    assert_eq!(
        s.get(b"a").unwrap().as_deref(),
        Some(&b"3"[..]),
        "開き直しても、最後の値"
    );
    assert_eq!(
        s.get(b"b").unwrap(),
        None,
        "削除の印があるので、古い put は生き返らない"
    );
    assert_eq!(s.recovery.records, 4);
    assert_eq!(s.recovery.truncated_bytes, 0);
}

#[test]
fn segments_roll_over() {
    let dir = tempdir("roll");
    let opts = Options {
        max_segment: 200,
        ..quick()
    };
    {
        let mut s = Store::open(&dir, opts).unwrap();
        for i in 0..50 {
            s.put(format!("k{i}").as_bytes(), format!("v{i}").as_bytes())
                .unwrap();
        }
        // 開き直す前にも読む（開き直すと、番地は読み直しで作り直されるので、書いたときの番地の誤りが隠れる）
        for i in 0..50 {
            assert_eq!(
                s.get(format!("k{i}").as_bytes()).unwrap(),
                Some(format!("v{i}").into_bytes()),
                "k{i}"
            );
        }
    }
    let n = segments(&dir).len();
    assert!(
        n > 3 && n < 20,
        "200 バイトごとに、次のファイルへ（{n} 個）"
    );
    let s = Store::open(&dir, opts).unwrap();
    for i in 0..50 {
        assert_eq!(
            s.get(format!("k{i}").as_bytes()).unwrap(),
            Some(format!("v{i}").into_bytes())
        );
    }
}

#[test]
fn torn_tail_is_truncated_at_every_cut() {
    // 3 つ書いて、最後のレコードを 0〜全部のバイトで切る（書いている途中でプロセスが止まった）
    let base = tempdir("torn-base");
    {
        let mut s = Store::open(&base, quick()).unwrap();
        s.put(b"a", b"1").unwrap();
        s.put(b"b", b"2").unwrap();
        s.put(b"c", b"333").unwrap();
    }
    let seg = segments(&base).pop().unwrap();
    let full = fs::read(&seg).unwrap();
    let last_len = 12 + 1 + 3;
    let keep = full.len() - last_len;
    for cut in 0..last_len {
        let dir = tempdir("torn");
        fs::write(dir.join("000001.log"), full.get(..keep + cut).unwrap()).unwrap();
        let mut s = Store::open(&dir, quick()).unwrap();
        assert_eq!(s.recovery.truncated_bytes, cut as u64, "cut {cut}");
        assert_eq!(s.get(b"b").unwrap().as_deref(), Some(&b"2"[..]));
        assert_eq!(
            s.get(b"c").unwrap(),
            None,
            "途中で切れた c は、なかったことになる"
        );
        // 切り捨てた後に書き足し、開き直しても読める（ごみの後ろに書き足していない）
        s.put(b"d", b"4").unwrap();
        drop(s);
        let s = Store::open(&dir, quick()).unwrap();
        assert_eq!(
            s.get(b"d").unwrap().as_deref(),
            Some(&b"4"[..]),
            "cut {cut}"
        );
        assert_eq!(s.recovery.truncated_bytes, 0);
    }
}

#[test]
fn corruption_in_last_segment_is_cut_in_older_segment_is_error() {
    let dir = tempdir("corrupt");
    let opts = Options {
        max_segment: 40,
        ..quick()
    };
    {
        let mut s = Store::open(&dir, opts).unwrap();
        for i in 0..10 {
            s.put(format!("k{i}").as_bytes(), b"vvvvvvvvvv").unwrap();
        }
    }
    let segs = segments(&dir);
    // 最後のセグメントの中身を壊す → そこから後ろを切り捨てて開ける
    let last = segs.last().unwrap();
    let mut data = fs::read(last).unwrap();
    let n = data.len();
    if let Some(b) = data.get_mut(n - 2) {
        *b ^= 0xff;
    }
    fs::write(last, &data).unwrap();
    let s = Store::open(&dir, opts).unwrap();
    assert!(s.recovery.truncated_bytes > 0);
    drop(s);
    // 古いセグメントを壊す → 誤り（黙って捨てない）
    let first = segs.first().unwrap();
    let mut data = fs::read(first).unwrap();
    if let Some(b) = data.get_mut(14) {
        *b ^= 0xff;
    }
    fs::write(first, &data).unwrap();
    match Store::open(&dir, opts) {
        Err(Error::Corrupt {
            segment: 1,
            offset: 0,
            ..
        }) => {}
        Err(e) => panic!("{e}"),
        Ok(_) => panic!("壊れた古いセグメントを、黙って読んだ"),
    }
}

/// 状態: k0..k19 を 5 回ずつ上書き、k3 と k7 を削除、小さいセグメント
fn build(dir: &Path, opts: Options) {
    let mut s = Store::open(dir, opts).unwrap();
    for round in 0..5 {
        for i in 0..20 {
            s.put(
                format!("k{i}").as_bytes(),
                format!("v{i}-{round}").as_bytes(),
            )
            .unwrap();
        }
    }
    s.delete(b"k3").unwrap();
    s.delete(b"k7").unwrap();
}

fn check_state(dir: &Path, opts: Options) {
    let s = Store::open(dir, opts).unwrap();
    for i in 0..20 {
        let got = s.get(format!("k{i}").as_bytes()).unwrap();
        if i == 3 || i == 7 {
            assert_eq!(got, None, "削除した k{i} が生き返った");
        } else {
            assert_eq!(got, Some(format!("v{i}-4").into_bytes()), "k{i}");
        }
    }
}

#[test]
fn compaction_shrinks_and_keeps_values() {
    let dir = tempdir("compact");
    let opts = Options {
        max_segment: 300,
        ..quick()
    };
    build(&dir, opts);
    let mut s = Store::open(&dir, opts).unwrap();
    let before_dead = s.dead_bytes();
    let (before, after) = s.compact().unwrap();
    assert!(
        before_dead > 0 && after < before / 3,
        "圧縮で小さくなる（{before} → {after}）"
    );
    assert_eq!(s.dead_bytes(), 0);
    s.put(b"new", b"x").unwrap();
    drop(s);
    check_state(&dir, opts);
    assert_eq!(
        Store::open(&dir, opts)
            .unwrap()
            .get(b"new")
            .unwrap()
            .as_deref(),
        Some(&b"x"[..])
    );
}

#[test]
fn compaction_crash_at_each_step_reopens_correctly() {
    let opts = Options {
        max_segment: 300,
        ..quick()
    };
    // 止まる場所: rename の前、古いセグメントを 0・1・2・3 個消した後
    let points = [
        CrashPoint::BeforeRename,
        CrashPoint::AfterDeletes(0),
        CrashPoint::AfterDeletes(1),
        CrashPoint::AfterDeletes(2),
        CrashPoint::AfterDeletes(3),
    ];
    for point in points {
        let dir = tempdir("crash");
        build(&dir, opts);
        let mut s = Store::open(
            &dir,
            Options {
                crash: Some(point),
                ..opts
            },
        )
        .unwrap();
        assert!(s.compact().is_err(), "{point:?}");
        drop(s);
        check_state(&dir, opts);
        assert!(
            !segments(&dir)
                .iter()
                .any(|p| p.to_string_lossy().ends_with(".tmp")),
            "開いたときに一時ファイルを消す"
        );
    }
}

#[test]
fn too_large_is_rejected() {
    let dir = tempdir("large");
    let mut s = Store::open(&dir, quick()).unwrap();
    assert!(matches!(
        s.put(&vec![0; record::MAX_KEY + 1], b"v"),
        Err(Error::TooLarge)
    ));
}
