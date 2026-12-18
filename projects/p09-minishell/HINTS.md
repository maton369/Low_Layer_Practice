# p09-minishell のヒント

## 段階 1（方向）

<details><summary>段に分ける</summary>

1 行を「字句（語と演算子に分ける）→ 構文（| でコマンドに分け、リダイレクトと引数に分ける）→ 展開（$ と引用符）→ 実行」の順に処理する。段ごとに型を決めておくと、段ごとに確かめられる（`src/minishell.h`）。

</details>

## 段階 2（考え方）

<details><summary>引用符はいつ外すか</summary>

字句解析では、引用符を外さずに語の一部として残す（引用符の中の空白や | で区切らないことだけを決める）。引用符を外すのは展開の段。`"$X"` と `$X` の違い（空白で分けるか）は、引用符が残っていないと決められない。

</details>

<details><summary>組み込みコマンドの実行の場所</summary>

パイプのない組み込みコマンドは、fork せずにシェルの中で実行する。リダイレクトがあれば、元の fd 0・1 を dup で取っておき、終わったら dup2 で戻す。

</details>

## 段階 3（具体的な手順）

<details><summary>Ctrl-C</summary>

プロンプトでは、SIGINT のハンドラは印を立てるだけにし、`SA_RESTART` を付けない。read が EINTR で戻ったら、読みかけの行を捨てて、プロンプトを出し直す。子を待つ間は SIGINT を無視し、子の中では exec の前に既定に戻す（無視は exec の後も引き継がれる）。

</details>

<details><summary>here document</summary>

本文は、構文解析のときに、同じ読み元から続きの行として読む。実行のときに一時ファイル（`mkstemp` で作り、すぐ `unlink`）に書き、先頭に戻した fd を fd 0 にする。

</details>
