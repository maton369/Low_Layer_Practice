# p12-webserv のヒント

## 段階 1（方向）

<details><summary>どこから作るか</summary>

ソケットを使わない部分（要求の解析・設定・パス）から作り、`tests/test_units.cpp` を通す。次に、p26 のループの上で「1 つの要求に固定の応答を返す」サーバーを作り、ファイル・Keep-Alive・CGI の順に足す。

</details>

## 段階 2（考え方）

<details><summary>少しずつ届く要求</summary>

解析器は「行を読む状態」と「長さを読む状態」を行き来する。行の途中で data が尽きたら、途中の分を取っておく。1 バイトずつ渡しても、まとめて渡しても、同じ結果になるかを確かめる（単体テストがそうしている）。

</details>

<details><summary>接続の状態</summary>

接続は「要求を待つ」と「応答を送る」を行き来する。応答を送る間は読まない。送り終えたら、取っておいた残り（パイプラインの次の要求）を、読む前に解析する。

</details>

<details><summary>2 種類の期限</summary>

要求を待つ期限は、待ち始めから数える（届いたバイトで延ばすと、1 バイトずつ送る相手を切れない）。送る期限は、送れるたびに延ばす。

</details>

## 段階 3（具体的な手順）

<details><summary>CGI の子</summary>

pipe2 を O_CLOEXEC で 2 つ作り、fork する。子では、止めておいたシグナルを外し、SIGPIPE を既定に戻し、dup2 で 0・1 につなぎ、chdir して execve する。親は自分の側をノンブロッキングにして、ループで見張る。子の回収は SIGCHLD（signalfd）で、WNOHANG で 0 が返るまで waitpid する。

</details>

<details><summary>大きいファイル</summary>

開いたファイルを接続に持たせ、送り残しが少なくなったら次を読んで足す。頭と最初の分は、1 回の send にまとめる。

</details>
