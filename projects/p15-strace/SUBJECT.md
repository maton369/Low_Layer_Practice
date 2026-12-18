# p15-strace: システムコールを追跡する

42 の Advanced の strace（パンフレットのカリキュラムマップのラベル）を参考に独自に設計した課題（`docs/42_MAPPING.md`）。

**状態: 解答あり**（入門: `docs/strace_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き）。

## 目的

`ptrace` で別のプロセスを止め、システムコールの入口と出口で番号・引数・戻り値を読む。p17（システムコールの入口）・p19（トラップ）・00-3（呼び出し規約: aarch64 は番号が x8、引数が x0〜x5、戻り値が x0）を、Linux の実物で確かめる。p43 で使った strace を、道具として使うだけでなく、仕組みとして説明できるようにする。

## 前提と依存

- 前提: p17-xv6_syscall、p19-xv6_traps、p23-supervisor（fork・wait・シグナル）、p18（別のプロセスのメモリは別の番地の世界）
- 依存: C。`lab` サービスの `SYS_PTRACE`（`compose.yaml`）で動く

## 仕様

```
ft_strace [-f] [-c] [--] コマンド [引数…]
```

- コマンドを子として起動し、execve から後のシステムコールを、標準エラーに strace と同じ形で 1 行ずつ書く: `openat(AT_FDCWD, "/etc/passwd", O_RDONLY) = 3`
  - 失敗は `= -1 ENOENT (No such file or directory)`。戻らないもの（`exit_group`）は `= ?`
  - パスは全部、バッファは 32 バイトまで書き、長ければ `"…"...`。表示できないバイトは 8 進（`"\177ELF"`）
  - `=` は 41 文字目にそろえる（strace と同じ）
- シグナルが届いたら `--- SIGUSR1 ---` を書き、そのシグナルを子に渡す。子が終わったら `+++ exited with 3 +++` か `+++ killed by SIGTERM +++`
- `-c`: 1 行ずつは書かず、最後にシステムコールごとの回数・エラーの回数・時間の表を書く（strace -c と同じ形）
- `-f`: fork・vfork・clone した子も追い、行の頭に `[pid N] ` を付ける
- 終了コードは子の終わり方（終了コード、またはシグナル n で 128 + n）。exec できなければ 127
- システムコールの番号から名前への表は、この環境のカーネルのヘッダから作る（`tools/gen_syscall_names.sh`）

### 簡略化

引数の書き方を知っているのは約 40 のシステムコールだけ（`src/format.c` の表）。ほかは最初の 3 つを 16 進で書く。構造体（`struct stat` など）の中身、フラグの名前（open 以外）は書かない。`-c` の時間の列は、strace と意味が違う（`src/stats.c`）。

### 使える関数

`fork`・`execvp`・`waitpid`・`ptrace`・`process_vm_readv`・`raise`・`clock_gettime`・`strerrorname_np`・`sigabbrev_np`・`getopt` などの C の標準ライブラリと Linux の関数。

## 完了条件

- `make test` がすべて通る
- 下の問いに答えられる

## テスト

`tests/run_tests.sh`。テスト用の子（`tests/progs/`）を、ft_strace とシステムの strace（6.19）の両方で追跡して比べる。

| 項目 | 確かめること |
|---|---|
| basic | write・openat・read・close・unlinkat の行（動的リンカーがライブラリを開いて読む行を含む）が、strace と 1 文字も違わない |
| basic | システムコールの名前の並びが、strace と同じ（mmap・munmap・mprotect を除く。`docs/strace_basics.md` 5 節） |
| basic | 終わりの 2 行（`exit_group(3) = ?`、`+++ exited with 3 +++`）と終了コード 3 |
| signals | SIGUSR1 を書いて子に渡し（ハンドラが動く）、SIGTERM で終わる（終了コード 143） |
| -c | write・openat・read・close の回数とエラーの数が、strace -c と同じ |
| -f | fork した子の write が `[pid 子] ` 付きで見える。`-f` なしでは見えない |
| 引数 | コマンドなしは失敗、exec の失敗は 127 |

`make validate` はスターターで失敗することを、`tests/mutants.sh` は解答にわざと誤りを入れた 5 つの版がそれぞれ失敗することを確かめる。

## 説明できるか

1. `PTRACE_SYSCALL` で止まったとき、入口と出口をどう区別するか。3 つの方法（自分で数える・arm64 の x7・`PTRACE_GET_SYSCALL_INFO`）の違いは何か
2. 子の文字列の引数（パス）を、なぜそのまま読めないか。どう読むか（`process_vm_readv`・`PTRACE_PEEKDATA`）
3. execve のパスを、出口ではなく入口で読む必要があるのはなぜか
4. 子は、なぜ execvp の前に自分を止める（`raise(SIGSTOP)`）のか
5. strace を付けるとプログラムが 200 倍遅くなったのはなぜか。`-e trace=write` で絞っても速くならず、`--seccomp-bpf` では速くなるのはなぜか（`docs/strace_basics.md` 4 節）
6. 届いたシグナルを、追跡する側が子に渡し忘れると、何が起きるか

## 発展

- `-p PID`（動いているプロセスに途中から付く。`PTRACE_SEIZE`・`PTRACE_INTERRUPT`）
- `--seccomp-bpf` と同じこと（seccomp のフィルタで、選んだシステムコールのときだけ止める）
- 構造体の引数（`newfstatat` の `struct stat`）を書く

## 参考

- man: `ptrace(2)`、`process_vm_readv(2)`、`syscall(2)`（アーキテクチャごとの呼び出し規約の表）
- Linux 7.0 の `arch/arm64/kernel/ptrace.c`（`ptrace_save_reg`。`docs/strace_basics.md` 6 節）
