# システムコールの入門（p17-xv6_syscall、02-2）

**公開の条件**: この課題は MIT 6.1810 の syscall lab を使う。講義の規則で解答を公開できないので、解答（interpose・attack の実装、gdb の問いの答え）は `labs/xv6-labs-2025/`（git 管理外）にだけ置いた。この資料は、xv6 の本と公開されている xv6 のコードで分かる原理と、Linux 側の観測だけを書く。

結果（2026-12-18）: `make grade` 45/45（answers・sandbox の 5 つ・attack・time）。

## 読む順番

```
  0 docs/syscall_basics.md（この資料）
  1 xv6 book 2 章、4.3・4.4 節（講義の指定）
  2 labs/xv6-labs-2025/ の user/usys.S（user/usys.pl から作られる）→ kernel/trampoline.S → kernel/trap.c の usertrap
    → kernel/syscall.c の syscall と argint・argaddr・argstr → kernel/sysproc.c・kernel/sysfile.c の sys_ 関数
  3 解答（labs/ の中だけ）: kernel/syscall.c・sysproc.c・proc.c・proc.h、user/attack.c、answers-syscall.txt、notes-syscall.md
```

## 1. ユーザーのプログラムが OS に頼むまで

`open("console", O_RDWR)` を呼ぶと、次の順に進みます（xv6 book 4.3・4.4 節）。

```
ユーザーモード                         スーパーバイザーモード（カーネル）
user/usys.S の open:
  li a7, SYS_open   番号を a7 に
  ecall             ───────────────>  stvec が指す trampoline の uservec へ飛ぶ
                                      ユーザーのレジスタを全部 trapframe に保存し、カーネルのページテーブルに切り替える
                                      usertrap（kernel/trap.c）: 原因（scause）が「ecall」なら syscall() を呼ぶ
                                      syscall（kernel/syscall.c）: trapframe->a7 の番号で表を引き、sys_open を呼ぶ
                                      戻り値を trapframe->a0 に書く
                                      usertrapret → userret: レジスタを trapframe から戻し、sret
  ret               <───────────────  a0 が open の戻り値（fd か −1）
```

- **番号で表を引く**: カーネルの入口は 1 つ（ecall）だけで、どの仕事かは a7 の番号で決まります。`kernel/syscall.c` の `syscalls[]` が「番号 → 関数」の表です。
- **引数はレジスタ**: 1 つ目の引数は a0、2 つ目は a1…（00-3 の呼び出し規約と同じ並び）。カーネルは、ecall のときに保存した `trapframe` から読みます（`argint`・`argaddr`）。
- **文字列は写す**: ユーザーが渡す文字列の番地は、ユーザーのページテーブルでの番地です。カーネルはそれを直接は読めず、また不正な番地かもしれないので、ページテーブルを引いて確かめながら、カーネルの箱に写します（`argstr` → `fetchstr` → `copyinstr`）。

## 2. プロセスごとの状態と、fork・使い回し

xv6 のプロセスは `struct proc`（`kernel/proc.h`）の表の 1 つの箱です。プロセスごとの設定を足すときは、次の 2 つに気をつけます。

- **fork で子に写すか**: `kfork`（`kernel/proc.c`）は、ページ・レジスタ・開いているファイル・名前を子に写します。ここに書かなかった欄は、子では 0 のままです。
- **箱の使い回し**: 終わったプロセスの箱は `freeproc` で空になり、次のプロセスが使います。消し忘れた欄は、次のプロセスに残ります。

## 3. 渡すページの中身を消すのは、カーネルの責任

この lab のブランチでは、わざと、カーネルがページを解放・確保するときに中身を消さないようにしてあります（`kernel/kalloc.c`・`kernel/vm.c` の `LAB_SYSCALL`）。すると、終わったプロセスが残したデータを、次にページを受け取ったプロセスが読めてしまいます（attack の課題）。

- プロセスの隔離は、ページテーブル（別の番地の世界）だけでなく、**ページを渡す前に 0 にすること** にも頼っています。
- Linux も、新しく渡すページを 0 で埋めます。p06 で、`mmap` で受け取った領域が 0 で埋まっていることを前提にしました【環境（Linux の mmap）】。

## 4. 観測（この環境の Linux）

```sh
docker compose run --rm lab bash projects/p17-xv6_syscall/examples/run_observe.sh
```

### 4.1 このコンテナにも、システムコールの絞り込みが掛かっている

```
NoNewPrivs:	0
Seccomp:	2
Seccomp_filters:	1
--- setarch -R（personality で番地のランダム化を止める）
setarch: failed to set personality to aarch64: Operation not permitted
```

【観測】`Seccomp: 2` は、seccomp のフィルタのモード（BPF のプログラムで、システムコールごとに許すか決める）が掛かっている印です。Docker は、既定でコンテナのプロセスに seccomp のフィルタを掛けます【環境（Docker の既定）】。`personality` の一部の使い方が拒否され、p01 の gdb で出た「番地のランダム化を止められない」（`Error disabling address space randomization: Operation not permitted`）の原因は、これと考えられます【推測（Docker の既定のフィルタの中身は読んでいない）】。

この lab の interpose は、seccomp を小さくしたものです（マスクで決めるか、プログラムで決めるかの違い）。

## 5. 実物を読む（Linux の arm64 のシステムコールの入口）

Linux 7.0 の `arch/arm64/kernel/syscall.c`（160 行。取得は `scripts/fetch_oss.sh`）。

```c
static void invoke_syscall(struct pt_regs *regs, unsigned int scno,
			   unsigned int sc_nr,
			   const syscall_fn_t syscall_table[])
{
	...
	if (likely(scno < sc_nr)) {
		syscall_fn_t syscall_fn;
		syscall_fn = syscall_table[array_index_nospec(scno, sc_nr)];
		ret = __invoke_syscall(regs, syscall_fn);
	} else {
		ret = do_ni_syscall(regs, scno);
	}

	syscall_set_return_value(current, regs, 0, ret);
```

```c
static void el0_svc_common(struct pt_regs *regs, int scno, int sc_nr, ...)
{
	...
	if (has_syscall_work(flags)) {
		...
		scno = syscall_trace_enter(regs);
		if (scno == NO_SYSCALL)
			goto trace_exit;
	}

	invoke_syscall(regs, scno, sc_nr, syscall_table);
```

| | xv6 | Linux（arm64） |
|---|---|---|
| 番号のレジスタ | a7 | x8（00-3 の呼び出し規約） |
| 番号の範囲の確認と表の引き方 | `num < NELEM(syscalls)` で `syscalls[num]` | `scno < sc_nr` で `syscall_table[array_index_nospec(...)]` |
| 戻り値 | `trapframe->a0` | `syscall_set_return_value`（x0） |
| 実行の前に止める仕組み | （lab で足した、マスクの判定） | `syscall_trace_enter`（ptrace・seccomp などが、番号を `NO_SYSCALL` にして止められる） |

- 同じ形です。番号で表を引き、戻り値をユーザーのレジスタに書きます。
- `array_index_nospec` は、範囲の確認をすり抜けて先読みで表の外を読む攻撃（Spectre の一種）を防ぐための書き方です【推測（関数の中身は読んでいない。名前とコメントの知識による）】。xv6 にはこの配慮がありません。
- strace や gdb がシステムコールを止められる（p43 の `strace -p`）のも、seccomp が拒否できるのも、この `syscall_trace_enter` を通るからです。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| ecall | environment call | RISC-V で、ユーザーモードからカーネルに入る命令（arm64 では svc） |
| trapframe | trap frame | カーネルに入るときに、ユーザーのレジスタを保存しておく箱 |
| トランポリン | trampoline | ユーザーとカーネルの両方のページテーブルに、同じ番地で置いてあるページ。切り替えの命令を置く |
| seccomp | secure computing mode | プロセスが使えるシステムコールを絞り込む Linux の仕組み |
