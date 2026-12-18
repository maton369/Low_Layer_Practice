// 読む順番 7/9
//   前に読む: src/dns.rs
//   次に読む: src/main.rs
//
// pcap を読み、tcpdump -nn -tt に近い 1 行にする解析器（標準ライブラリだけ）。
//   pcap::open → Records（パケットを 1 つずつ）→ Printer::packet（Ethernet から上へ、層ごとに解く）
// どの入力でも panic しない（Cargo.toml の lints と overflow-checks、tests/robustness.rs で確かめる）。

pub mod bytes;
pub mod dns;
pub mod ip;
pub mod pcap;
pub mod print;
pub mod tcp;

pub use print::Printer;

/// pcap のファイル全体を、行の並びにする（main と tests が使う）。
/// 読めたパケットの行と、途中で見つけたファイルの誤り（あれば）を返す。
///   例: tcp4.pcap → (["1797593378.640607 IP 127.0.0.1.42504 > …", …], None)
pub fn render(file: &[u8]) -> (Vec<String>, Option<pcap::PcapError>) {
    let (_, records) = match pcap::open(file) {
        Ok(v) => v,
        Err(e) => return (Vec::new(), Some(e)),
    };
    let mut printer = Printer::new();
    let mut lines = Vec::new();
    for rec in records {
        match rec {
            Ok(r) => lines.push(format!(
                "{}.{:06} {}",
                r.sec,
                r.usec,
                printer.packet(r.data, r.len)
            )),
            Err(e) => return (lines, Some(e)),
        }
    }
    (lines, None)
}
