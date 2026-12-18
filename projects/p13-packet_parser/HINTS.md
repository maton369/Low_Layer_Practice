# p13-packet_parser のヒント

## 段階 1（方向）

<details><summary>どこから作るか</summary>

pcap の頭とパケットの頭を読み、パケットごとに「時刻 + 長さ」だけを書くところから始める。次に Ethernet → IPv4 → TCP と 1 層ずつ足し、そのたびに tcpdump の出力と比べる（`tests/run_tests.sh`）。

</details>

## 段階 2（考え方）

<details><summary>範囲の外を読まない</summary>

添字を使わず、「off から n バイト、なければ誤り」を返す読み手（`src/bytes.rs` の Buf）を 1 つ作り、全部の層がそれだけで読む。誤りは `?` で一番外まで返し、そこで " [|層の名前]" を書く。

</details>

<details><summary>相対の番号</summary>

2 つの向きを 1 つの会話として表に入れる。キーの向きを、ポートの大小で決める。ACK の印のあるパケットだけが表を使う。

</details>

## 段階 3（具体的な手順）

<details><summary>tcpdump と合わない</summary>

`diff <(target/release/packet_parser f.pcap) <(tcpdump -nn -tt -r f.pcap)` で、最初に違う行を見る。tcpdump の `print-*.c` の、その表示を作る `ND_PRINT` を探す（`labs/oss/tcpdump-4.99.6`）。

</details>

<details><summary>記録が切れたときの印</summary>

TCP のオプションの種類・長さが読めないときと、中身が読めないときで、印が違う（docs 3 節）。

</details>
