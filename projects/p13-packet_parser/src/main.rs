// 読む順番 8/9
//   前に読む: src/lib.rs
//   次に読む: tests/robustness.rs、tests/run_tests.sh
//
// packet_parser <file.pcap>
//   各パケットを 1 行で標準出力に書く（tcpdump -nn -tt -r と同じ形を目指す）。
//   ファイルが壊れていれば、読めた所までを書いてから、標準エラーに理由を書いて 1 で終わる。

use std::io::Write;
use std::process::ExitCode;

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().collect();
    let [_, path] = args.as_slice() else {
        eprintln!("usage: packet_parser <file.pcap>");
        return ExitCode::from(2);
    };
    let file = match std::fs::read(path) {
        Ok(f) => f,
        Err(e) => {
            eprintln!("packet_parser: {path}: {e}");
            return ExitCode::from(1);
        }
    };
    let (lines, error) = packet_parser::render(&file);
    let stdout = std::io::stdout();
    let mut out = std::io::BufWriter::new(stdout.lock());
    for line in &lines {
        // 読む側（head など）が先に閉じたら、書くのをやめる（EPIPE。Rust は SIGPIPE を無視にしているので、誤りとして返る）
        if writeln!(out, "{line}").is_err() {
            return ExitCode::SUCCESS;
        }
    }
    let _ = out.flush();
    if let Some(e) = error {
        eprintln!("packet_parser: {e}");
        return ExitCode::from(1);
    }
    ExitCode::SUCCESS
}
