// 読む順番 5/5
//   前に読む: src/lib.rs
//   次に読む: tests/store.rs、tests/run_tests.sh
//
// kvlog <dir> <命令>
//   put <key> <value> | get <key> | del <key> | compact | stats
//   load <n> [--no-sync]  key0..key{n-1} に value0.. を書き、1 つ書き終えるごとに "ok i" を書く（壊すテストが使う:
//                         途中で kill -9 しても、"ok" を書いた分は残っているはず）
//   check <n>             key0..key{n-1} が全部あり、値が正しいか（なければ 1 で終わる）
//   bench <n> [--no-sync] n 回の put にかかった時間

use std::io::Write;
use std::process::ExitCode;
use std::time::Instant;

use kvlog::{Options, Store};

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().collect();
    let (Some(dir), Some(cmd)) = (args.get(1), args.get(2)) else {
        eprintln!("usage: kvlog <dir> put|get|del|compact|stats|load|check|bench ...");
        return ExitCode::from(2);
    };
    let no_sync = args.iter().any(|a| a == "--no-sync");
    let opts = Options {
        sync: !no_sync,
        ..Options::default()
    };
    let mut store = match Store::open(dir, opts) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("kvlog: {e}");
            return ExitCode::from(1);
        }
    };
    let arg = |i: usize| args.get(i).map(String::as_str).unwrap_or("");
    let num = |i: usize| arg(i).parse::<u64>().unwrap_or(0);
    let result = match cmd.as_str() {
        "put" => store.put(arg(3).as_bytes(), arg(4).as_bytes()).map(|_| ()),
        "del" => store.delete(arg(3).as_bytes()),
        "get" => match store.get(arg(3).as_bytes()) {
            Ok(Some(v)) => {
                println!("{}", String::from_utf8_lossy(&v));
                Ok(())
            }
            Ok(None) => return ExitCode::from(1),
            Err(e) => Err(e),
        },
        "compact" => store
            .compact()
            .map(|(before, after)| println!("compacted {before} -> {after} bytes")),
        "stats" => store.disk_bytes().map(|disk| {
            let r = store.recovery;
            println!(
                "keys {} disk {} dead {} replayed {} truncated {}",
                store.len(),
                disk,
                store.dead_bytes(),
                r.records,
                r.truncated_bytes
            );
        }),
        "load" => {
            let stdout = std::io::stdout();
            let mut out = stdout.lock();
            let mut r = Ok(());
            for i in 0..num(3) {
                // 値は少し長めにして、kill -9 がレコードの途中に当たりやすくする
                let value = format!("value{i}-{}", "x".repeat(200));
                r = store.put(format!("key{i}").as_bytes(), value.as_bytes());
                if r.is_err() {
                    break;
                }
                // put が戻った（sync なら fdatasync まで済んだ）後で、"ok" を書く
                let _ = writeln!(out, "ok {i}");
                let _ = out.flush();
            }
            r
        }
        "check" => {
            for i in 0..num(3) {
                let want = format!("value{i}-{}", "x".repeat(200));
                match store.get(format!("key{i}").as_bytes()) {
                    Ok(Some(v)) if v == want.as_bytes() => {}
                    other => {
                        eprintln!("key{i}: {other:?}");
                        return ExitCode::from(1);
                    }
                }
            }
            Ok(())
        }
        "bench" => {
            let n = num(3);
            let start = Instant::now();
            let mut r = Ok(());
            for i in 0..n {
                r = store.put(format!("k{i}").as_bytes(), &[b'v'; 100]);
                if r.is_err() {
                    break;
                }
            }
            let secs = start.elapsed().as_secs_f64();
            println!(
                "{n} puts in {:.3} s ({:.0} puts/s, sync={})",
                secs,
                n as f64 / secs,
                !no_sync
            );
            r
        }
        _ => {
            eprintln!("kvlog: unknown command {cmd}");
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("kvlog: {e}");
            ExitCode::from(1)
        }
    }
}
