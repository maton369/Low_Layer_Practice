# strace を作る入門（p15-strace）

strace は、別のプロセスのシステムコールを 1 つずつ止めて、番号・引数・戻り値を読む道具です。Linux では `ptrace` というシステムコールでそれができます。gdb も同じ `ptrace` の上に作られています。この課題では、strace の基本の部分を C の 5 ファイルで作りました。

結果（2026-12-18）:

- `make test` 10/10（5 回続けて）。
- `make validate` OK。
- `tests/mutants.sh`: わざと誤りを入れた 5 つの版は、どれも失敗しました。
- 動的リンカーがライブラリを読む行（`read(3, "\177ELF\2\1\1\3\0…"..., 832) = 832`）を含めて、システムの strace 6.19 と 1 文字も違わない行を書けました。

## 読む順番

```
  0 docs/strace_basics.md（この資料）
  1 前提: p17 の docs/syscall_basics.md（システムコールの入口）、p19 の docs/traps_basics.md、
          p23 の docs/supervisor_basics.md（fork・wait・シグナル）
  2 src/ft_strace.h → src/main.c → src/trace.c → src/format.c → src/stats.c
  3 tools/gen_syscall_names.sh（番号 → 名前の表を作る）
  4 tests/run_tests.sh → tests/mutants.sh → examples/x7.c → examples/cost.c → examples/run_observe.sh
```

## 1. ptrace の約束: 止まる → 親が起きる → 読む → 動かす

```
  ft_strace（追跡する側、tracer）                 子（追跡される側、tracee）
                                                 ptrace(PTRACE_TRACEME); raise(SIGSTOP)
  waitpid ← 子の SIGSTOP で起きる                 （止まっている）
  PTRACE_SETOPTIONS（追跡の仕方を決める）
  PTRACE_SYSCALL ─────────────────────────────> 動く。次のシステムコールの入口で止まる
  waitpid ← 起きる                               （止まっている: openat の入口）
  PTRACE_GET_SYSCALL_INFO で番号と引数を読む
  PTRACE_SYSCALL ─────────────────────────────> カーネルが openat を実行し、出口で止まる
  waitpid ← 起きる                               （止まっている: openat の出口）
  戻り値を読んで 1 行書く
  PTRACE_SYSCALL ─────────────────────────────> …
```

- 子が止まるたびに、子と ft_strace の間で、プロセスの切り替えが 2 回起きます。システムコール 1 つで止まりは 2 回（入口と出口）なので、切り替えは 4 回です。これが、4 節で見る重さの原因です。
- 子が execvp の前に自分を止めるのは、親が `PTRACE_SETOPTIONS` を終える前に、子の execve が終わってしまわないようにするためです。

### 止まりの理由を見分ける

| 理由 | `waitpid` の status | 何をするか |
|---|---|---|
| システムコールの入口・出口 | `WSTOPSIG == SIGTRAP \| 0x80` | 入口: 番号と引数を取っておく。出口: 1 行書く |
| execve が成功した | `status >> 16 == PTRACE_EVENT_EXEC` | 何もしない |
| fork など（`-f`） | `status >> 16 == PTRACE_EVENT_FORK` など | 何もしない（新しい子は自動で追跡される） |
| シグナルが届いた | それ以外 | `--- SIGxxx ---` を書き、そのシグナルを子に渡して動かす |

- `0x80` を付けてもらう（`PTRACE_O_TRACESYSGOOD`）のは、本物の SIGTRAP（ブレークポイントなど）と区別するためです。
- 届いたシグナルは、追跡する側が `PTRACE_SYSCALL` の 4 つ目の引数で渡さないと、子は受け取らなかったことになります。【観測】`tests/mutants.sh` で渡すのをやめると、SIGUSR1 のハンドラが動かず、SIGTERM でも終わらなくなりました（終了コード 0）。
- 【観測】`PTRACE_O_TRACEEXEC` を外すと、execve の成功が「イベント」ではなく、ふつうの SIGTRAP として子に届きます。それを子に渡すと、子は SIGTRAP で終わりました（終了コード 133 = 128 + 5）。

## 2. 入口と出口をどう区別するか（3 つの方法）

| 方法 | 仕組み | 弱いところ |
|---|---|---|
| 自分で数える | 止まるたびに「入口・出口」を交互に切り替える | 1 回でも数え違えると、以後が全部ずれる（execve やシグナルの割り込み） |
| arm64 の x7 | カーネルが、止まりのたびに x7 を入口 0・出口 1 に書き換えて見せる | arm64 だけ。止まっている間は、x7 の本当の値が見えない |
| `PTRACE_GET_SYSCALL_INFO` | カーネルに「今は入口か出口か」を聞く（Linux 5.3 から） | 古いカーネルにはない |

この解答は 3 つ目を使いました。

### 観測: arm64 の x7

```sh
docker compose run --rm lab bash projects/p15-strace/examples/run_observe.sh
```

```
getpid の止まり: x7 = 0（0 = 入口、1 = 出口）、x8 = 172、x0 = 0
getpid の止まり: x7 = 1（0 = 入口、1 = 出口）、x8 = 172、x0 = 21
子が svc の後に読んだ x7 は 0x1234 のまま（終了コード 0）
```

- 【観測】子は x7 に 0x1234 を入れてから getpid（x8 = 172）を呼びました。追跡する側からは、入口で x7 = 0、出口で x7 = 1 に見えました。子が戻った後の x7 は 0x1234 のままでした。
- 【観測】出口の x0 は 21（子の PID）でした。aarch64 の戻り値は x0 に入ります（00-3 の呼び出し規約）。

Linux 7.0 の `arch/arm64/kernel/ptrace.c`:

```c
	/*
	 * We have some ABI weirdness here in the way that we handle syscall
	 * exit stops because we indicate whether or not the stop has been
	 * signalled from syscall entry or syscall exit by clobbering a general
	 * purpose register (ip/r12 for AArch32, x7 for AArch64) in the tracee
	 * and restoring its old value after the stop. This means that:
	 *
	 * - Any writes by the tracer to this register during the stop are
	 *   ignored/discarded.
	 ...
	 */
	*regno = (is_compat_task() ? 12 : 7);
	saved_reg = regs->regs[*regno];
	regs->regs[*regno] = dir;
```

```c
static int report_syscall_entry(struct pt_regs *regs)
{
	...
	saved_reg = ptrace_save_reg(regs, PTRACE_SYSCALL_ENTER, &regno);
	ret = ptrace_report_syscall_entry(regs);
	...
	regs->regs[regno] = saved_reg;
```

- 止まる直前に x7 を取っておき（`saved_reg`）、入口・出口の印（`dir`）を入れ、追跡する側が動かした後に元に戻しています。観測のとおりです。
- コメント自身が「ABI weirdness（変なところ）」と書いています。止まっている間に追跡する側が x7 を書き換えても無視されます。gdb で x7 を書き換えるような使い方とぶつかるので、`PTRACE_GET_SYSCALL_INFO` が足されたと考えられます【推測（足された理由のコミットは読んでいない）】。
- p17 で読んだ `syscall_trace_enter`（`arch/arm64/kernel/syscall.c`）が、ここ（`report_syscall_entry`）を呼びます。strace が止められるのは、システムコールの入口のこの道を通るからです。

## 3. 子のメモリを読む

引数のパス（`"/etc/passwd"`）は、子のメモリの番地として届きます。ft_strace と子は別の番地の世界なので（p18）、その番地を自分のポインタとして読んでも、子の文字列は読めません。

- `process_vm_readv`: カーネルが、2 つのプロセスのページテーブルを引いて、子のメモリから自分のメモリに写します。この解答は、ページの境目をまたぐと後ろのページで失敗しうるので、ページごとに分けて読みます。
- `PTRACE_PEEKDATA`: 8 バイトずつ読むので、長い文字列では遅くなります。
- **execve のパスは入口で読みます**。execve が成功すると、子のメモリは新しいプログラムに置き換わり、出口ではパスの文字列がもうありません。この解答は、execve だけ入口で行を作っておき、出口で戻り値を付けて書きます。

## 4. 観測: 追跡の重さ

getppid を 100000 回呼ぶプログラム（`examples/cost.c`）の時間です【観測】。

| 追跡 | 1 回目 | 2 回目 | 3 回目 |
|---|---|---|---|
| なし | 33 ms | 31 ms | 30 ms |
| ft_strace -c | 6185 ms | 6359 ms | 6382 ms |
| strace -c | 6398 ms | 6338 ms | 6522 ms |
| strace -c -e trace=write | 6549 ms | 6520 ms | 6384 ms |
| strace --seccomp-bpf -c -e trace=write | 49 ms | 41 ms | 34 ms |

- 追跡すると、約 200 倍遅くなりました。システムコール 1 回につき、止まりが 2 回、プロセスの切り替えが 4 回、`waitpid` と `ptrace` のシステムコールも何回か増えるからです。
- `-e trace=write`（write だけを表示）で絞っても、速くなりませんでした。絞るのは表示だけで、子は全部のシステムコールで止まっています。
- `--seccomp-bpf` では、追跡なしに近い速さでした。seccomp のフィルタ（p17 の Docker の絞り込みと同じ仕組み）を子に付けて、write のときだけ止めるよう、カーネルの中で選ばせます。getppid では止まりません。
- 実務では、本番のサーバーに strace を付けると、そのプロセスが大きく遅くなります。p43 で使った `strace -p` は、短い時間だけにします。常に見たいときは、eBPF の道具（bpftrace など。08 で扱う）を使います。

## 5. strace と比べて分かったこと

テストでは、同じ子を ft_strace と strace の両方で追跡し、行を比べます。比べて初めて分かった、strace 6.19 の書き方【観測】:

- `=` は 41 文字目にそろえます（呼び出しが短ければ空白で詰める）。
- 表示できないバイトは 8 進で、次の文字が数字なら 3 桁にします（`"\0001"` と `"\0end"` を区別するため）。
- `exit_group` は戻らないので `= ?` と書き、`-c` の回数には入れません（合計が 1 つ少なかった）。

同じ子でも、実行ごとに mmap・munmap の回数が変わりました（2 回目の実行で munmap が 1 つ多かった）。動的リンカーがライブラリを境目にそろえて置くとき、番地のランダム化（ASLR）で選ばれた番地しだいで、余りを munmap するかが変わるためと考えられます【推測】。このコンテナでは ASLR を止められない（p17 の seccomp）ので、テストでは、この 3 つを比べる対象から外しました。

## 6. テスト自体の確認で分かったこと

わざと誤りを入れた版のうち、この環境では結果が変わらず、テストで見分けられないものが 2 つありました。どちらも、この解答の守りが今の環境では使われていない、という意味です。

- **execve の前の止まりも書く**: 誤りを入れた版でも、最初の行は execve でした【観測】。glibc の `raise` は、全部のシグナルを止めてから自分に送り、止めた設定を戻すシステムコールが終わってからシグナルが届きます（ft_strace 自身を strace で見ると、`rt_sigprocmask(SIG_BLOCK, ~[], …)` と `rt_sigprocmask(SIG_SETMASK, [], …)` が並んでいた【観測】）。そのため、子が止まった時点で残りのシステムコールは execve だけになると考えられます【推測】。別の libc では違いうるので、守りは残しました。
- **-f の子の最初の SIGSTOP を子に渡す**: 渡すと子はもう一度 SIGSTOP で止まりますが、その止まりも「最初の SIGSTOP」として扱われ、次は渡さずに動かすので、結果が同じになると考えられます【推測】。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| 追跡する側・される側 | tracer / tracee | ptrace で止める側と、止められる側 |
| システムコールの止まり | syscall-stop | システムコールの入口・出口で、子が止まって親に知らせること |
| シグナル配達の止まり | signal-delivery-stop | 子にシグナルが届いたときの止まり。親が渡すかを決める |
| process_vm_readv | process_vm_readv | 別のプロセスのメモリを読むシステムコール |
| seccomp-bpf | seccomp BPF | システムコールごとに、許す・拒否する・追跡する側に知らせるを、カーネルの中の小さなプログラムで決める仕組み |
