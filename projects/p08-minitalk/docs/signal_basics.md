# シグナルの入門（p08-minitalk を読む前に）

シグナルは、カーネルがプロセスに送る「番号だけの知らせ」です。届くと、プロセスがそのとき何をしていても止めて、登録しておいた関数（ハンドラ）を呼びます。p08 は、SIGUSR1（0）と SIGUSR2（1）の 2 種類だけで文字列を 1 ビットずつ送る課題です。シグナルが通信に向かない理由を、作って測って確かめます。

## 読む順番

```
  0 docs/signal_basics.md（この資料）
  1 src/minitalk.h   ビットとシグナルの対応（図）         使う: なし
  2 src/server.c     受け取る側（ハンドラは値を置くだけ）   使う: p02-ft_printf、p01-libft
  3 src/client.c     送る側（1 ビットごとに応答を待つ）     使う: p01-libft
```

## 1. シグナルが届くまで

```
  クライアント                カーネル                               サーバー
  kill(120, SIGUSR2) ──────>  サーバーの「保留中」の印の SIGUSR2 を立てる
                              （サーバーが受け付けていれば）
                              サーバーの処理を止め、ハンドラを呼ぶ ──>  on_bit(SIGUSR2, info, …)
                              ハンドラが終わったら、止めた所から再開 ──>  （元の処理の続き）
```

- **保留中（pending）の印は、シグナルの種類ごとに 1 ビット** です。数を数えません。ハンドラが呼ばれる前に同じシグナルがもう一度来ると、印はもう立っているので、何も変わりません（1 回にまとめられる）【仕様（POSIX はふつうのシグナルの数を保証しない）】【環境（Linux は 1 つだけ覚える。7 節で読む）】。
- そのため、1 ビット送るたびにサーバーからの応答を待たないと、ビットを取りこぼします（SUBJECT.md の問い 1。4.2 節で実際に取りこぼした）。

## 2. ハンドラでしてよいこと（SUBJECT.md の問い 2・3）

ハンドラは、プロセスの処理の **どこにでも** 割り込みます。たとえば、メインの処理が `malloc` の途中でロックを持っているときに、ハンドラの中でも `malloc` を呼ぶと、同じロックを取ろうとして止まります（p06 の mutex と同じ）。そのため、ハンドラの中で呼んでよい関数は、割り込まれても壊れないと決められたもの（async-signal-safe。`write`・`kill` など。man `signal-safety(7)`）だけです。

この課題では、ハンドラは **値を置くだけ** にしました（`server.c` の `on_bit`）。バイトの組み立て・`write`・応答の `kill` は、メインのループで行います。

ハンドラとメインで共有する変数は `volatile sig_atomic_t` にします。

- `volatile`: コンパイラは、ループの中で変わらないように見える変数を、レジスタに置いたまま読み直さないことがあります。ハンドラが書き換えたことに気づけるよう、毎回メモリから読ませます【仕様】。
- `sig_atomic_t`: 書いている途中で割り込まれない大きさの整数です【仕様（C17 7.14）】。

## 3. 待ち方: pause ではなく sigsuspend（SUBJECT.md の問い 4）

```c
  // pause を使う、誤りうる待ち方
  while (!g_ack)      // ← ここで g_ack を見た直後、pause の前に応答が届いてハンドラが動くと…
    pause();          // ← もう応答は来ないのに眠り続ける
```

この作りでは、2 つのことを 1 つの操作にしています。

1. ふだんはシグナルを止めておく（`sigprocmask(SIG_BLOCK, …)`）。止めている間に届いたシグナルは保留になり、ハンドラは呼ばれない
2. 待つときは `sigsuspend(&old)` を使う。「止めていたシグナルを受け付ける」と「眠る」を 1 つの操作で行い、ハンドラが動いたら戻る（戻ったときは、また止まった状態）

`g_ack` を見てから眠るまでの間に届いた応答は保留になっていて、`sigsuspend` を呼んだ瞬間にハンドラが動くので、見逃しません。

## 4. 観測の実演

```sh
docker compose run --rm lab bash projects/p08-minitalk/examples/run_observe.sh
```

（最適化したビルド。サニタイザなし）

### 4.1 サーバーのシグナルの設定（/proc）

```
SigPnd:	0000000000000000     ← このスレッドの保留中のシグナル
ShdPnd:	0000000000000000     ← プロセス全体の保留中のシグナル
SigBlk:	0000000000000000     ← 止めているシグナル
SigCgt:	0000000000000a00     ← ハンドラを登録しているシグナル
```

【観測】読み方: 16 進の各ビットが、シグナルの番号 − 1 の位置にあたります。`0xa00` = 2 進 `1010 0000 0000` は、10 番目のビット（SIGUSR1 = 10 番）と 12 番目のビット（SIGUSR2 = 12 番）です【環境（Linux のシグナルの番号）】。`SigBlk` が 0 なのは、表示した瞬間、サーバーが `sigsuspend` で待っていて、止めていたシグナルを一時的に受け付けていたからです。

### 4.2 応答を待たないと、取りこぼす

応答を待たずに `hello` を送るクライアント（[`examples/client_noack.c`](../examples/client_noack.c)。わざと誤った作り）を、送る間隔を変えて 5 回ずつ動かしました。

| 送る間隔 | 5 回の結果（サーバーの出力） |
|---|---|
| 0 µs | 5 回とも何も出ない（ビットを失い、最後の 0x00 がそろわない） |
| 10 µs | 5 回とも `hello` |
| 100 µs | 4 回 `hello`、**1 回は何も出ない** |
| 1000 µs | 5 回とも `hello` |

【観測】間隔を空けても確実にはなりません（100 µs でも 1 回失った）。サーバーがハンドラを呼ぶ前に次のシグナルが来るかは、そのときのスケジューリング次第だからです。確実にするには、相手が受け取ったことを確かめる（応答を待つ）しかありません。

**観測で見つけて直したこと**: 最初の版では、壊れた送り方の途中のバイトがサーバーにたまったまま残り、次のクライアントの文字列の頭に混ざりました（`helhello`）。送り主が変わったら、ためていた行も捨てるように直しました（`server.c` の 5）。

### 4.3 速さ

| 送り方 | 1 万バイト |
|---|---|
| シグナル（1 ビットごとに応答） | 363 ms（80008 ビット、1 ビットあたり約 4.5 µs） |
| pipe（`printf … \| cat`） | 約 11 ms（cat の起動を含む） |

【観測】1 ビットの往復には、kill（システムコール）→ カーネルがサーバーを起こす → ハンドラ → sigsuspend から戻る → 応答の kill → クライアントを起こす、が入ります。2 回のシステムコールと、2 回のプロセスの切り替え（スケジューリング）です（SUBJECT.md の問い 5。02-2・02-4 で詳しく扱う）。pipe は 1 回の write で数 KiB を渡せるので、1 バイトあたりではシグナルより何桁も速くなります。

### 4.4 システムコールの数（strace -c、`hello`）

```
 kill             48
 rt_sigsuspend    48   （48 errors）
 rt_sigprocmask    1
```

【観測】`hello` の 5 バイト + 0x00 = 6 バイト = 48 ビットで、kill も sigsuspend も 48 回です。`rt_sigsuspend` は毎回「エラー」と数えられています。sigsuspend は、ハンドラが動いて戻るとき、いつも −1（EINTR: シグナルで中断された）を返す決まりだからです【仕様】。エラーではなく、ふつうの戻り方です。C の関数名は `sigsuspend` ですが、システムコールの名前は `rt_sigsuspend` です【環境】。

## 5. 実物を読む（Linux の kernel/signal.c）

Linux 7.0 の `kernel/signal.c`（5050 行。この環境のカーネルは 7.0.14-linuxkit）で、シグナルを送るときの処理を読みました（取得は `scripts/fetch_oss.sh`、`labs/oss/linux-7.0/`。ライセンスは GPL）。

```c
static inline bool legacy_queue(struct sigpending *signals, int sig)
{
	return (sig < SIGRTMIN) && sigismember(&signals->signal, sig);
}

static int __send_signal_locked(int sig, struct kernel_siginfo *info, ...)
{
	...
	pending = (type != PIDTYPE_PID) ? &t->signal->shared_pending : &t->pending;
	/*
	 * Short-circuit ignored signals and support queuing
	 * exactly one non-rt signal, so that we can get more
	 * detailed information about the cause of the signal.
	 */
	result = TRACE_SIGNAL_ALREADY_PENDING;
	if (legacy_queue(pending, sig))
		goto ret;
	...
	sigaddset(&pending->signal, sig);      // 保留中の印を立てる
```

読み取れること:

- `legacy_queue` は「ふつうのシグナル（番号が SIGRTMIN より小さい）で、すでに保留中の印が立っている」なら真です。そのとき `__send_signal_locked` は何もせずに `ret` へ行き、**0（成功）を返します**。送った側の `kill` は成功するので、まとめられて失われたことに気づけません。
- コメントの「queuing exactly one non-rt signal」が、1 節の「1 つしか覚えない」の根拠です。
- SIGRTMIN 以上のシグナル（リアルタイムシグナル）は、この短絡をせず、来た数だけ列（`sigqueue`）に積みます。シグナルで確実に数を伝えたいなら、リアルタイムシグナルを使う方法があります【推測（列に積む側のコードは読んでいない）】。
- `kill(pid, …)` はプロセス全体に送るので、`shared_pending`（4.1 節の `ShdPnd`）のほうに印が立ちます。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| シグナル | signal | カーネルがプロセスに送る、番号だけの知らせ |
| ハンドラ | signal handler | シグナルが届いたときに、処理を止めて呼ばれる関数 |
| 保留中 | pending | 届いたが、まだハンドラを呼んでいないシグナル。種類ごとに 1 ビットの印 |
| シグナルを止める | block / mask | 届いても保留にしておき、ハンドラを呼ばない設定（sigprocmask） |
| async-signal-safe | async-signal-safe | ハンドラの中で呼んでも安全と決められた関数（write・kill など） |
| EINTR | — | 「シグナルで中断された」という戻り値の理由 |
