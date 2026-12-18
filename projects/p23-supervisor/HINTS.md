# p23-supervisor のヒント

## 段階 1（方向）

<details><summary>全体の形</summary>

メインのループ 1 つで、「シグナルが届いた」「待ちの時間が来た」の 2 種類の出来事を待つ。`poll` で self-pipe の読む側を待ち、時間切れ（timeout）を「次に何かをする時刻」までにする。

</details>

## 段階 2（考え方）

<details><summary>self-pipe</summary>

起動時に pipe を作り、両端を非ブロック（`O_NONBLOCK`）と exec で閉じる（`FD_CLOEXEC`）にする。ハンドラは、シグナルの番号の 1 バイトを書く側に `write` するだけ（`errno` を保存して戻す）。メインのループは、読む側が読めるようになったら読み、番号ごとに処理する。

</details>

<details><summary>回収</summary>

SIGCHLD は、何個の子が終わっても 1 回にまとめられることがある（p08 の保留中のシグナル）。`waitpid(-1, &status, WNOHANG)` を 0 が返るまで繰り返して、終わった子を全部回収する。

</details>

## 段階 3（具体的な手順）

<details><summary>止めるときの時間の扱い</summary>

SIGTERM を送った時刻 + `-t` を「SIGKILL の期限」として覚えておき、`poll` の timeout をそこまでにする。`clock_gettime(CLOCK_MONOTONIC)` を使う（時計を合わせ直しても戻らない）。

</details>

<details><summary>子の側</summary>

`fork` の後の子で、`setpgid(0, 0)`、`setrlimit(RLIMIT_NOFILE, …)`、`execvp`。exec に失敗したら `_exit(127)`（シェルと同じ。p07）。

</details>
