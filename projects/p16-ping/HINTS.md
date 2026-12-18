# p16-ping のヒント

## 段階 1（方向）

<details><summary>どこから作るか</summary>

チェックサムと echo の組み立て・解析（ソケットなし）を作り、単体テストを通す。次に raw ソケットで 1 回だけ送って受け、ループバックで往復時間を出す。最後に、間隔・回数・統計・誤りを足す。

</details>

## 段階 2（考え方）

<details><summary>往復時間</summary>

送った時刻を、要求のデータに入れておく。応答はデータをそのまま返すので、受けた時刻との差が往復時間になる。時計は CLOCK_MONOTONIC を使う。

</details>

<details><summary>raw ソケットで届くもの</summary>

IP のヘッダから届く。ICMP の始まりは IHL × 4 から。ほかのプロセスの ping の応答も届くので、id で選ぶ。

</details>

## 段階 3（具体的な手順）

<details><summary>ping ソケットの誤り</summary>

IP_RECVERR を付けると、ICMP の誤りが誤りの列に入り、poll が POLLERR を返す。recvmsg(MSG_ERRQUEUE) で読み、付随データの sock_extended_err から type・code、SO_EE_OFFENDER から送り元を取る。本文は自分の要求なので、seq が分かる。

</details>

<details><summary>システムの ping と合わない</summary>

iputils の ping_common.c の finish と gather_statistics を読む（labs/oss/iputils-20250605）。比べるときは、時間の数を消して形だけを比べる（tests/run_tests.sh の normalize）。

</details>
