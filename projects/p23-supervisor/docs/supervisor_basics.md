# プロセスの監視役の入門（p23-supervisor、02-8）

systemd・supervisord・Kubernetes の kubelet・コンテナの init（tini）は、どれも「子プロセスを起動し、終わったら回収し、方針に従って起動し直し、止めるときは SIGTERM → 期限 → SIGKILL」をしています。この課題では、それを C の 5 ファイル（コメントを含めて 541 行）で作りました。

結果（2026-12-18）: `make test` 13/13（3 回続けて）。`make validate` OK。解答にわざと誤りを入れた 6 つの版（`tests/mutants.sh`）は、どれもテストで失敗しました。

## 読む順番

```
  0 docs/supervisor_basics.md（この資料）
  1 前提: p07 の docs/pipex_basics.md（fork・exec・wait）、p08 の docs/signal_basics.md（ハンドラの制限、保留中のシグナル）
  2 src/supervisor.h   設定と状態の型
  3 src/options.c      引数を読む
  4 src/selfpipe.c     シグナルを pipe の 1 バイトに変える
  5 src/child.c        子を起動する（setpgid・setrlimit・execvp）
  6 src/main.c         メインのループ（回収・再起動・止める）
  7 tests/run_tests.sh → tests/mutants.sh → examples/run_observe.sh
```

## 1. 全体の形: 1 つのループで、2 種類の出来事を待つ

```
            ┌─────────────── main.c のループ ───────────────┐
            │                                              │
            │  poll(self-pipe の読む側, 次の予定までの ms)    │
            │      │                                       │
  シグナル ──┼─> ハンドラ ─> pipe に 1 バイト ─> poll が起きる │
            │      │                                       │
            │      ├─ SIGCHLD        → 回収（waitpid を繰り返す）│
            │      ├─ SIGTERM/SIGINT → 子のグループに SIGTERM、 │
            │      │                   SIGKILL の期限を決める    │
            │      └─ 時間切れ        → 再起動 / SIGKILL        │
            └──────────────────────────────────────────────┘
```

- 状態（動いている子の PID、再起動の回数、次の予定の時刻）を書き換えるのは、メインのループの関数だけです。ハンドラは状態に触りません。
- 「次に何かをする時刻」を `poll` の待ち時間にするので、タイマーのスレッドもシグナル（`alarm`）も要りません。systemd や nginx などの多くのサーバーも、同じ「イベントループ」の形をしています【推測（それぞれのコードは読んでいない）】。

## 2. なぜ self-pipe か

ハンドラの中では、async-signal-safe な関数（`write` など）しか使えません（p08）。そこで、ハンドラはフラグを立てるだけにして、メインのループで処理したくなります。しかし、フラグだけでは次の競合で止まります。

```
  メインのループ                         シグナル
  if (g_flag) …   ← 0 なので何もしない
                                        SIGCHLD が届く → ハンドラ: g_flag = 1
  poll(…, -1)     ← 眠る。もうシグナルは来ないので、g_flag = 1 のまま永久に眠る
```

self-pipe では、ハンドラが pipe に 1 バイト書きます。`poll` の前に届いた分も「読めるデータ」として pipe に残るので、`poll` はすぐに起きます。

- pipe は非ブロックにします。一杯のときにハンドラの `write` が待つと、メインの処理も止まったままになります。
- pipe は `FD_CLOEXEC` にします。しないと、子が exec した後も pipe の 2 つの fd を持ち続けます。【観測】`tests/mutants.sh` で CLOEXEC を外すと、`-f 16` の子が開けた数が 13 から 11 に減りました。
- 同じことを、Linux の `signalfd`（シグナルを fd から読む）や、tini の `sigtimedwait`（5 節）でもできます。

## 3. 回収とゾンビ

子が終わっても、親が `wait` するまで、カーネルは子の終わり方（終了コード）を残しておきます。この状態のプロセスが **ゾンビ** です（`ps` で `<defunct>`、`/proc/<pid>/stat` の状態 `Z`）。メモリはほとんど使いませんが、PID を 1 つ使い続けます。

- SIGCHLD は、2 つの子が続けて終わっても 1 回にまとめられることがあります（p08 の保留中のシグナル）。そのため `waitpid(-1, …, WNOHANG)` を、回収できるものがなくなるまで繰り返します。
- 親が先に終わったプロセス（孤児）は、PID 1 の子になります。Linux では、`prctl(PR_SET_CHILD_SUBREAPER)` をしたプロセスがあれば、そちらの子になります【仕様（prctl(2)）】。

### コンテナの PID 1

コンテナの中では、最初に起動したプロセスが PID 1 です。孤児は全部 PID 1 の子になるので、**PID 1 が回収しなければゾンビがたまります**。アプリのプログラムは、自分が起動していない孫を回収するようには書かれていないことが多いので、tini（`docker run --init`）のような小さな init を PID 1 に置きます。

## 4. 観測（この環境）

```sh
docker compose run --rm lab bash projects/p23-supervisor/examples/run_observe.sh
```

### 4.1 孤児の行き先

```
PID 1: bash examples/run_observe.sh
監視役 （PID 25）: 孫 29 の親は 1
  孫が終わった後: なし（回収された）
監視役 -s（PID 37）: 孫 41 の親は 37
  孫が終わった後: なし（回収された）
```

- 【観測】`docker compose run` で起動したこのコンテナの PID 1 は、観測のスクリプトを動かしている bash でした（compose の設定で init を使っていない）。
- 【観測】`-s` なしでは、孫の親は PID 1（bash）になりました。`-s` ありでは、監視役（37）になりました。
- 【観測】どちらも、孫が終わった後にゾンビは残りませんでした。bash は、自分が起動していない子（もらった孤児）も回収していると考えられます【推測（bash のコードは読んでいない）】。PID 1 が回収しないプログラムなら、ここに `Z` が残ります。

監視役自身を PID 1 にすると（`docker compose run --rm -T lab projects/p23-supervisor/supervisor -r no -- sh -c '(sleep 0.2 &); …; sleep 1'`）:

```
supervisor: start pid=7
sh の PID 7、監視役（親）1
supervisor: reaped orphan pid=9
supervisor: exit pid=7 code=0
```

【観測】`-s` を付けなくても、PID 1 には孤児が来るので、監視役が孫（9）を回収しました。

### 4.2 self-pipe の動き（strace）

```
[pid    54] write(2, "supervisor: start pid=55\n", 25)
[pid    54] ppoll([{fd=3, events=POLLIN}], 1, NULL, NULL, 0 <unfinished ...>
--- SIGCHLD {si_signo=SIGCHLD, si_code=CLD_EXITED, si_pid=55, ..., si_status=3, ...} ---
write(4, "\21", 1)                      = 1
rt_sigreturn({mask=[]})                 = -1 EINTR (Interrupted system call)
read(3, "\21", 1)                       = 1
wait4(-1, [{WIFEXITED(s) && WEXITSTATUS(s) == 3}], WNOHANG, NULL) = 55
write(2, "supervisor: exit pid=55 code=3\n", 31)
wait4(-1, 0xffffc1a9cfc4, WNOHANG, NULL) = -1 ECHILD (No child processes)
read(3, 0xffffc1a9cf97, 1)              = -1 EAGAIN (Resource temporarily unavailable)
```

- 【観測】監視役は `ppoll`（aarch64 の Linux には `poll` のシステムコールがなく、glibc の `poll` は `ppoll` を呼ぶ【推測（glibc のコードは読んでいない）】）で眠っていました。SIGCHLD が届くと、ハンドラが fd 4（pipe の書く側）に `\21`（= 17 = SIGCHLD）を 1 バイト書きました。
- 【観測】`rt_sigreturn` が `-1 EINTR` を返しました。p19 で読んだとおり、`rt_sigreturn` は戻したレジスタの x0 をそのまま返します。ここでは、割り込まれた `ppoll` の戻り値（−EINTR）が見えています。
- 【観測】メインのループは fd 3 から 1 バイト読み、`wait4`（`waitpid` の中身）で子 55 を回収し、もう一度 `wait4` して ECHILD（子がいない）、もう一度 `read` して EAGAIN（pipe が空）で止まりました。2 節・3 節の繰り返しが、そのとおりに動いています。

## 5. 実物を読む（tini 0.19.0）

tini は、Docker の `--init` で使われる小さな init です（`src/tini.c` 681 行。取得は `examples/run_observe.sh` の 4。SHA-256 は 48b98296…bf11f）。

シグナルの受け方は、self-pipe ではなく **全部のシグナルを止めておき、`sigtimedwait` で取り出す** 形です。

```c
int wait_and_forward_signal(sigset_t const* const parent_sigset_ptr, pid_t const child_pid) {
	siginfo_t sig;

	if (sigtimedwait(parent_sigset_ptr, &sig, &ts) == -1) {
		...
	} else {
		/* There is a signal to handle here */
		switch (sig.si_signo) {
			case SIGCHLD:
				...
				break;
			default:
				...
				/* Forward anything else */
				if (kill(kill_process_group ? -child_pid : child_pid, sig.si_signo)) {
```

回収は、この解答と同じく `waitpid(-1, …, WNOHANG)` の繰り返しです。

```c
int reap_zombies(const pid_t child_pid, int* const child_exitcode_ptr) {
	...
	while (1) {
		current_pid = waitpid(-1, &current_status, WNOHANG);
		...
				if (current_pid == child_pid) {
					if (WIFEXITED(current_status)) {
						...
						*child_exitcode_ptr = WEXITSTATUS(current_status);
					} else if (WIFSIGNALED(current_status)) {
						/* Our process was terminated. Emulate what sh / bash
						 * would do, which is to return 128 + signal number.
						 */
						*child_exitcode_ptr = 128 + WTERMSIG(current_status);
```

| | この解答 | tini |
|---|---|---|
| シグナルの受け方 | ハンドラ → self-pipe → `poll` | 全部止めて `sigtimedwait`（ハンドラなし） |
| 待ちながら時刻も見る | `poll` の待ち時間 | `sigtimedwait` の待ち時間（`ts`） |
| 回収 | `waitpid(-1, WNOHANG)` を繰り返す | 同じ |
| 終了コード | 128 + シグナルの番号 | 同じ（コメントに「sh / bash と同じ」） |
| 子のグループに送るか | いつもグループ | `-g` のとき（`kill_process_group`） |
| subreaper | `-s` | `-s`（PID 1 でないときに使う） |
| 再起動 | する | しない（init なので、子が終わったら自分も終わる） |

- `sigtimedwait` の形は、ハンドラが割り込むことがないので、async-signal-safe を気にしなくて済みます。そのかわり、シグナル以外（fd の読み書き）を同時に待てません。この解答は、将来「子の出力を pipe で受ける」（SUBJECT.md の発展）を足せるように、`poll` の形にしました。

## 6. 実務への接続: 再起動の待ち

`-d` を 0 にすると、起動してすぐ落ちる子を、CPU を使い切る速さで起動し続けます。ログも一瞬で埋まります。実務の監視役は、これを次のように防ぎます。

- systemd: `RestartSec=`（再起動までの待ち）と、`StartLimitIntervalSec=`・`StartLimitBurst=`（一定時間に何回まで起動するか。超えたらあきらめる）【推測（systemd.unit(5) の知識による。この環境では確かめていない）】
- Kubernetes: 起動に失敗し続けるコンテナを、待ちを 2 倍ずつ延ばしながら起動し直す（`CrashLoopBackOff`）【推測（同上）】

この解答の `-n`（回数の上限）と `-d`（固定の待ち）は、その一番簡単な形です。SUBJECT.md の発展で、待ちを 2 倍ずつ延ばす（指数バックオフ）に変えられます。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| ゾンビ | zombie | 終わったが、親がまだ wait していないプロセス |
| 孤児 | orphan | 親が先に終わったプロセス。PID 1 か subreaper の子になる |
| subreaper | child subreaper | 自分の子孫の孤児を引き取る、と宣言したプロセス（Linux） |
| プロセスグループ | process group | まとめてシグナルを送れるプロセスの組。`kill(-pgid, sig)` |
| self-pipe | self-pipe trick | ハンドラが自分宛ての pipe に書き、メインのループがそれを待つ方法 |
| async-signal-safe | async-signal-safe | ハンドラの中で呼んでも安全な関数 |
| 指数バックオフ | exponential backoff | 失敗が続くたびに、待ちを 2 倍ずつ延ばす |
