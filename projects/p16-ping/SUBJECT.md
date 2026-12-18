# p16-ping: ICMP の ping

42 の Advanced の ft_ping を参考に独自に設計した課題（`docs/42_MAPPING.md`）。**状態: 解答あり**（入門: `docs/ping_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く）。

## 目的

raw ソケットと ICMP のデータグラムソケット（ping ソケット）で ICMP の echo を送受信し、チェックサム・往復時間・TTL・損失・ICMP の誤りを扱う。ネットワークの名前空間で小さなネットワークを組み、`tc netem` で遅延・重複・損失を入れて、システムの ping（iputils）と並べて確かめる。

## 前提と言語

- 前提: p13（IPv4 のヘッダ）、p29（ルーター・TTL）、00-1（バイト順）
- 言語: C（C の標準ライブラリと Linux のソケット）
- raw ソケット・名前空間・netem には root が要る（`lab-priv`）

## 仕様

`ft_ping [-c 回数] [-i 間隔] [-W 待ち時間] [-t TTL] [-s 大きさ] [-q] [-k raw|dgram] <ホスト>`

- 表示の形は、iputils 20250605 の ping と同じ（`PING …` の行、応答の行、`From … icmp_seq=… <誤り>`、統計の 2 行）。名前は引き直さない
- ping ソケットを先に試し、作れなければ raw（-k で片方に決める）
- 応答は id（raw のとき）と seq で見分ける。同じ seq の 2 つ目は `(DUP!)`。チェックサムの合わない応答は `(BAD CHECKSUM!)`
- ICMP の誤り: raw はパケットから、ping ソケットは誤りの列（`IP_RECVERR`・`MSG_ERRQUEUE`）から受け、`+N errors` に数える
- `-c` の全部に答えがそろったら終わる。そろわなければ、最後に送ってから `-W` 秒（既定 10）待つ。SIGINT で統計を書いて終わる
- 終わりの値: 応答があれば 0、なければ 1、使い方・名前・ソケットの誤りは 2

## 完了条件

- `make test`（lab-priv の root）がすべて通ること。
- 下の問いに答えられること。

## テスト

`tests/run_tests.sh`（新しいネットワークとマウントの名前空間の中で、自分・ルーター・相手の 3 つをつなぐ）:

- 単体（`tests/test_units.c`、23 項目）: チェックサム（RFC 1071 の例、奇数、桁上がり）、組み立てと解析（IHL・id・こだま・壊れた中身・切れたパケット・誤りの中の要求）、統計と表示の形
- システムの ping と同じ引数で動かし、時間の数を消した形と終わりの値が同じか（raw と ping ソケットで、ループバック・ルーターの先・TTL 1・unreachable・prohibit・大きいデータ・-q）、名前が引けないとき
- 特権のない利用者: 許可なしで Permission denied、許可ありで ping ソケットで届き、誤りの列から TTL 切れを受ける
- netem: 遅延（システムの ping と平均がそろう）、重複（`(DUP!)` の数が同じ）、損失（数と割合が合う）
- SIGINT、応答なしで 1、Sanitizer の報告なし

`make validate` はスターターでテストが失敗することを、`tests/mutants.sh` はわざと誤りを入れた 7 つの版が、それぞれ失敗することを確かめる。

## 説明できるか

1. ICMP のチェックサムの計算と、バイト順の関係
2. 応答を自分の要求と対応させるのに、何の欄を使うか。往復時間をどこから求めるか
3. raw ソケットと ping ソケットで、受け取るもの・要る権限・誤りの受け方はどう違うか
4. netem の loss 30% で、損失が 30% にならないのはなぜか
5. ルーターの ICMP の誤りが、届かないことがあるのはなぜか

## 発展

- traceroute（TTL を 1 から増やし、誤りを返すルーターを並べる）
- IPv6（ICMPv6。チェックサムに疑似ヘッダが入る）
- `-f`（flood）と、送る速さの上限

## 参考

- RFC 792（ICMP）、RFC 1071（チェックサム）、RFC 1812 4.3.2.3（ICMP の誤りの中身の長さ）
- man: `icmp(7)`（ping ソケット・ICMP_FILTER）、`ip(7)`（IP_RECVERR・IP_RECVTTL）、`tc-netem(8)`
- iputils 20250605 の `ping/ping.c`・`ping/ping_common.c`
