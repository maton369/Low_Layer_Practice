# p07-pipex のヒント

## 段階 1（方向）

<details><summary>全体の形</summary>

pipe を作り、子を 2 つ fork する。子 1 は stdin を infile、stdout を pipe の書き込み側に、子 2 は stdin を pipe の読み込み側、stdout を outfile に付け替える。親は pipe の両端を閉じてから、2 つの子を待つ。

</details>

## 段階 2（考え方）

<details><summary>閉じる fd</summary>

各プロセスで「使わない fd」をすべて閉じる。dup2 で付け替えた後の元の fd も閉じる。閉じ忘れの確認は 02-1 の `/proc/<pid>/fd`。

</details>

<details><summary>終了コード</summary>

親は最後の子の pid を覚えておき、`waitpid` の status から `WIFEXITED`・`WEXITSTATUS`（シグナルで終わったら 128 + シグナル番号）で終了コードを作る。

</details>

## 段階 3（具体的な手順）

<details><summary>PATH を探す</summary>

envp から `PATH=` で始まる要素を探し、`:` で分ける。各ディレクトリに `/コマンド名` をつないで `access(path, X_OK)` で確かめる。見つからなければ 127。見つかったが `execve` が EACCES で失敗したら 126。

</details>
