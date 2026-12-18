# p13-packet_parser: パケット解析器

独自の課題（`docs/42_MAPPING.md`）。**状態: 解答あり**（入門: `docs/packet_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く）。

## 目的

pcap ファイルを読み、Ethernet・ARP・IPv4/IPv6・TCP/UDP・ICMP・DNS のヘッダを自分で解き、tcpdump と同じ 1 行にする。00-1 のバイト順とビット操作、p29 のプロトコルの層を、実際のバイトで結び付ける。信頼できない入力を、panic せずに読む（00-5 の ELF リーダーと同じ）。

## 前提と言語

- 前提: 00-1（エンディアン・ビット演算）、p29（TCP/IP の層）
- 言語: Rust（標準ライブラリだけ。`nom` などの解析ライブラリは使わない）

## 仕様

`packet_parser <file.pcap>`

- 各パケットを、`tcpdump -nn -tt -r <file>`（tcpdump 4.99.6）と同じ 1 行で書く。
- 対応する範囲:
  - pcap: µs と ns、両方のバイト順。linktype は Ethernet だけ。
  - ARP の問い合わせと返事。
  - IPv4（オプション・断片の印・壊れた長さ）と IPv6（拡張ヘッダなし）。
  - TCP: 印、相対の番号、オプション（mss・sackOK・TS・nop・wscale・sack・eol ほか）、記録が切れたときの ` [|tcp]` と ` [|tcp]>`。
  - UDP（ポート 53 は DNS）。
  - ICMP の echo と到達不能。ICMPv6 の echo。
  - DNS の問い（型・EDNS0）と答え（A・AAAA・CNAME・NS・PTR・MX）、名前の圧縮。
  - 知らない ethertype は、16 進で書く。
- ファイルが壊れていれば、読めた所までを書き、標準エラーに理由を書いて 1 で終わる。
- どんな入力でも panic しない。

## 完了条件

- `make test` がすべて通ること。
- 下の問いに答えられること。

## テスト

`tests/run_tests.sh`:

- `cargo clippy -D warnings`。`Cargo.toml` で添字（`indexing_slicing`）を禁じている。
- `cargo test`（`tests/robustness.rs`）:
  - pcap のバイト順と精度の 4 通り、壊れたファイル
  - IHL から求めるヘッダの長さ、相対の番号（一周をまたぐ場合も）、DNS の圧縮の罠
  - 壊した入力 2 万回・でたらめのフレーム 5 万回・すべての長さで切ったパケットで、panic しない
- tcpdump との比べ合わせ（`tests/pcaps/*.pcap`、7 つ）:
  - `tests/make_pcaps.sh` が記録したもの: tcp4・tcp6・dns・icmp・arp・trunc
  - `tests/craft.py` が手で作った壊れたパケット: craft

`make validate` は、スターターでテストが失敗することを確かめる。`tests/mutants.sh` は、わざと誤りを入れた 7 つの版が、それぞれ失敗することを確かめる。

## 説明できるか

1. IPv4 のヘッダの長さが可変なのはなぜか。どの欄から求めるか
2. TCP のシーケンス番号の相対値（tcpdump の表示）は、どう計算しているか。2 つの向きを 1 つの会話にするには
3. pcap の数とパケットの中の数で、バイト順が違うのはなぜか。読み手はどう見分けるか
4. 記録が切れたとき、tcpdump が ` [|tcp]` と ` [|tcp]>` を書き分けるのはなぜか
5. DNS の名前の圧縮で、無限ループを防ぐにはどうするか
6. でたらめの入力のテストが、誤りを見つけられないのはどんなときか

## 発展

- pcapng、Linux の cooked（linktype 113）、VLAN
- TCP の中身の解析（HTTP の要求の行など）
- 巨大なファイルを、全部を読まずに少しずつ読む（mmap か、固定の大きさのバッファ）
- cargo-fuzz でカバレッジを見ながら探す（p40）

## 参考

- RFC 791（IPv4）、8200（IPv6）、9293（TCP）、768（UDP）、1035（DNS）、826（ARP）
- tcpdump 4.99.6 の `print-tcp.c`・`print-domain.c`・`print-ip.c`・`print-udp.c`
