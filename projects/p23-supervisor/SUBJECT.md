# p23-supervisor: プロセスの監視役（小さな systemd）

元のカリキュラムのモジュール 02-8 を、projects の形（仕様 → 前提の資料 → 解答を読む）に移した課題（2026-12-18 の学習者の指示。`projects/README.md`）。systemd・supervisord・Kubernetes の kubelet・コンテナの init（tini）がしていることを、小さく作る。

**状態: 解答あり**（入門: `docs/supervisor_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き。p01〜p08 と同じ形）。

## 目的

子プロセスを起動・監視し、落ちたら方針に従って再起動し、SIGTERM を受けたら子に終了を伝えて待ち、期限を過ぎたら SIGKILL する。シグナル・wait・ゾンビ・プロセスグループ・リソース制限（setrlimit）を、実務のプロセス管理の形で組み合わせる。

## 前提と依存

- 前提: p07-pipex（fork・exec・wait）、p08-minitalk（シグナルとハンドラの制限）、p19（トラップとシグナルのフレーム）
- 依存: なし（C の標準ライブラリと POSIX だけ）

## 仕様

```
supervisor [-r no|on-failure|always] [-n 最大の再起動回数] [-d 再起動までの待ち ms]
           [-t 終了の期限 ms] [-f 子の fd の上限] [-s] -- コマンド [引数…]
```

| 引数 | 既定 | 意味 |
|---|---|---|
| `-r` | `on-failure` | 子が終わったときに再起動するか。`no`: しない。`on-failure`: 終了コードが 0 以外か、シグナルで終わったときだけ。`always`: いつも |
| `-n` | 5 | 再起動の回数の上限。超えたらあきらめて終わる |
| `-d` | 100 | 子が終わってから再起動するまでの待ち（ミリ秒） |
| `-t` | 2000 | SIGTERM を子に送ってから SIGKILL を送るまでの期限（ミリ秒） |
| `-f` | （変えない） | 子の開ける fd の数の上限（`RLIMIT_NOFILE`） |
| `-s` | （しない） | 自分を subreaper にする。子が残した孫（親が先に終わったプロセス）も自分の子になり、回収する |

動き:

- 子は自分のプロセスグループの先頭として起動する（`setpgid`）。シグナルは子のプロセスグループ全体に送る
- 監視役が SIGTERM か SIGINT を受けたら、子のグループに SIGTERM を送り、子が終わるのを待つ。`-t` の期限を過ぎたら SIGKILL を送る。止めている間は再起動しない
- 子が終わったら、方針と回数に従って、`-d` の待ちの後に起動し直す。再起動しないときは監視役も終わる
- 監視役の終了コードは、最後の子の終わり方: 終了コードならその値、シグナル n で終わったなら 128 + n
- 終わった子は必ず回収し、ゾンビを残さない
- シグナルハンドラの中では、async-signal-safe な関数だけを使う。ハンドラはシグナルの番号を self-pipe に書くだけにし、処理はメインのループで行う

### 標準エラーに書く記録（テストが読む）

```
supervisor: start pid=<pid>
supervisor: exit pid=<pid> code=<n>          （終了コードで終わった）
supervisor: exit pid=<pid> signal=<n>        （シグナルで終わった）
supervisor: restart <k>/<最大>
supervisor: giving up after <k> restarts
supervisor: stopping: SIGTERM sent to group <pgid>
supervisor: stopping: SIGKILL sent to group <pgid>
supervisor: reaped orphan pid=<pid>          （-s で、孫を回収した）
```

### 使える関数

`fork`、`execvp`、`waitpid`、`kill`、`setpgid`、`setrlimit`、`sigaction`、`sigemptyset`、`pipe`、`fcntl`、`poll`、`read`、`write`、`dprintf`、`clock_gettime`、`getopt`、`strtol`、`prctl`（`-s` のため。Linux だけ）、`_exit`、`exit`、`strerror`。

## 完了条件

- `make test` がすべて通る
- 下の問いに答えられる

## テスト

`tests/run_tests.sh`。テスト用の子（`tests/helpers/`: すぐ失敗する・SIGTERM を無視する・fd を開けるだけ開く）を起動して、次を確かめる。

| 項目 | 確かめること |
|---|---|
| 再起動の方針 | `on-failure` で失敗し続ける子は 1 + 上限 回起動され、あきらめる。成功した子は再起動しない。`always` は成功しても再起動する。`no` は 1 回だけ |
| 終了コード | 最後の子の終了コード、シグナルなら 128 + n |
| 止める | SIGTERM で子が終わり、すぐに監視役も終わる。SIGTERM を無視する子には、期限の後に SIGKILL を送る（期限より前には終わらず、期限から大きく遅れない） |
| プロセスグループ | 子が起動した孫にも SIGTERM が届く |
| fd の上限 | `-f 16` で、子は 13 個（0・1・2 の後）までしか開けない |
| ゾンビ | 再起動の待ちの間、監視役の子にゾンビが残っていない。`-s` で、孫を回収する |
| 引数 | コマンドがない・不正な方針は 0 以外で終わる |

参照の実装は `src/`（解答）。スターター（`tests/reference/starter/`）ではテストが失敗することを `make validate` で確かめる。

## 説明できるか

1. シグナルハンドラの中で printf や malloc を呼んではいけないのはなぜか（async-signal-safe）。この解答では、ハンドラで何をして、何をメインのループに回しているか
2. self-pipe を使わずに、ハンドラでフラグを立てて `poll` に戻るのを待つ形にすると、どんな競合で止まりうるか
3. 子が終わったのに wait しないと何が残るか。コンテナの PID 1 が、自分の起動していない孫まで回収しなければならないのはなぜか
4. SIGTERM を子のプロセスだけでなく、プロセスグループに送るのはなぜか
5. 再起動の待ち（`-d`）がない、または固定だと、起動してすぐ落ちる子で何が起きるか。実務の systemd・Kubernetes はどうしているか（`docs/supervisor_basics.md`）

## 発展

- 再起動の待ちを、失敗が続くたびに 2 倍にする（指数バックオフ）。しばらく動き続けたら元に戻す
- self-pipe を `signalfd` に置き換え、違いをまとめる
- 子の標準出力・標準エラーを pipe で受け、行の先頭に時刻を付けて書く（ログの収集）

## 参考

- man: `signal-safety(7)`、`waitpid(2)`、`setpgid(2)`、`setrlimit(2)`、`prctl(2)`（`PR_SET_CHILD_SUBREAPER`）、`poll(2)`
- systemd の `Restart=`・`RestartSec=`・`TimeoutStopSec=`・`KillMode=`、tini（コンテナの小さな init）
