# p08-minitalk のヒント

## 段階 1（方向）

<details><summary>1 バイトの送り方</summary>

上位ビットから（または下位ビットから。サーバーと揃える）8 回、ビットが 0 なら SIGUSR1、1 なら SIGUSR2 を送る。サーバーは 8 ビットたまったら 1 バイトとして書く。

</details>

## 段階 2（考え方）

<details><summary>サーバーの状態</summary>

「組み立て中のバイト」「受け取ったビットの数」「今の送り主の PID」を、ハンドラから触れる変数に持つ。ハンドラは 1 ビットを足し、8 ビットたまれば write し、送り主に応答の kill を返す。

</details>

<details><summary>クライアントの待ち方</summary>

応答のシグナルをブロックしておき（`sigprocmask`）、1 ビット送るたびに `sigsuspend` で応答を待つ。ブロックしておかないと、送った直後・待つ直前に応答が届いて、永久に待つことがある。

</details>

## 段階 3（具体的な手順）

<details><summary>送り主の PID</summary>

`sigaction` に `SA_SIGINFO` を付け、ハンドラを `void h(int sig, siginfo_t *info, void *ctx)` の形にする。`info->si_pid` が送り主。

</details>
