# トラップとスタックの入門（p19-xv6_traps、02-4）

**公開の条件**: この課題は MIT 6.1810 の traps lab を使います。講義の規則で解答を公開できないので、解答（アセンブリの問いの答え、backtrace、sigalarm・sigreturn）は `labs/xv6-labs-2025/`（git 管理外）にだけ置きました。この資料に書くのは、xv6 の本・公開されている xv6 のコード・課題文で分かる原理と、Linux 側の観測だけです。

結果（2026-12-18）: `make grade` 95/95（answers・backtrace・alarmtest の test0〜3・usertests・time）。

## 読む順番

```
  0 docs/traps_basics.md（この資料）
  1 xv6 book 4 章（講義の指定）
  2 labs/xv6-labs-2025/ の kernel/trampoline.S → kernel/trap.c の usertrap・prepare_return → kernel/proc.h の struct trapframe
  3 解答（labs/ の中だけ）: kernel/printf.c の backtrace、kernel/trap.c・sysproc.c の alarm、answers-traps.txt、records/
  4 examples/frames.c → examples/alarm.c → examples/run_observe.sh（Linux での観測）
```

## 1. 課題の 3 つ

| 課題 | 何を学ぶか |
|---|---|
| RISC-V のアセンブリ（問いに答える） | 引数のレジスタ、インライン化、`jal` と ra、リトルエンディアン、可変長の引数 |
| backtrace | 関数を呼ぶたびにスタックに積まれる箱（フレーム）と、それをつなぐフレームポインタ |
| alarm（sigalarm・sigreturn） | 割り込みでユーザーのプログラムを止め、別の関数を実行させ、元の所へ元のレジスタのまま戻す |

## 2. スタックのフレームと、フレームポインタの鎖

関数を呼ぶと、その関数はスタック（下に向かって伸びる）に自分の箱を作り、戻り先（ra）と、呼び出し元の箱の位置（フレームポインタ、fp）を保存します。fp をたどると、呼び出しの鎖を逆にたどれます。これが backtrace（gdb の `bt`）です。

```
  番地（大）
  ┌──────────────────────┐ ← c の fp
  │ 戻り先（c を呼んだ後） │   fp−8    ┐
  │ b の fp               │   fp−16   │ c の箱（RISC-V の xv6 の並び）
  │ c の局所変数…          │           ┘
  ├──────────────────────┤ ← walk の fp
  │ 戻り先（walk の後）    │   fp−8
  │ c の fp               │   fp−16 ── たどると、1 つ上の箱へ
  │ …                     │
  └──────────────────────┘
  番地（小）  ← sp
```

- xv6 では、カーネルのスタックはプロセスごとに 1 ページです。fp がそのページから出たら、鎖の終わりです（課題文のヒント）。
- 置き場所は、CPU と呼び出し規約で違います【環境】:

| | RISC-V（xv6、GCC） | arm64（この環境の Linux、AAPCS64） |
|---|---|---|
| fp のレジスタ | s0 | x29 |
| fp が指すもの | 箱の上端 | フレームレコード（16 バイト） |
| 戻り先 | fp − 8 | fp + 8 |
| 呼び出し元の fp | fp − 16 | fp + 0 |

- フレームポインタを作らない最適化（`-fomit-frame-pointer`）をすると、この鎖は使えません。そのときは、コンパイラが残す巻き戻しの表（`.eh_frame`）でたどります（glibc の `backtrace`、gdb）【推測（glibc と gdb がどちらの方法を使ったかは、この観測では確かめていない）】。p43 で、ASan の報告を読めたのはこの仕組みのおかげです。

## 3. alarm: ユーザーのプログラムに、割り込みで別の関数を実行させる

ユーザーのプログラムが走っているときに時計の割り込みが来ると、CPU はトランポリンを通ってカーネルの `usertrap` に入ります。このとき、ユーザーのレジスタは全部 **trapframe** に保存されています（p17 の 1 節）。カーネルがユーザーに戻るときは、trapframe の値を戻して、`epc`（戻る先の命令の番地）から再開させます。

そこで、ハンドラーを呼ぶには **戻る先（epc）をハンドラーの番地に書き換えれば** よいことになります。難しいのは、ハンドラーが終わった後に、割り込まれた所へ **割り込まれたときのレジスタのまま** 戻ることです。

```
  ユーザー                      カーネル
  foo を実行中（epc=X、a0=1337）
     ── 時計の割り込み ──────>  usertrap: n 回目なので
                               ・trapframe の全部を取っておく（写し）
                               ・epc をハンドラーの番地にする
  ハンドラーを実行 <──────────  （sret）
  （a0 などを自由に壊す）
  sigreturn() ── ecall ──────>  写しで trapframe を元に戻す（epc=X、a0=1337）
  foo の続き（epc=X）<───────   （sret）
```

課題が確かめること（alarmtest、課題文）:

- **全部のレジスタを戻す**（test1）。ハンドラーは普通の C の関数なので、呼び出し規約で「呼ばれた側が壊してよい」レジスタ（a0〜a7、t0〜t6）を壊します。割り込まれた側は、まさか関数が呼ばれたとは知らないので、全部戻す必要があります。
- **再入しない**（test2）。ハンドラーの実行中に次の割り込みでハンドラーをもう一度呼ぶと、写しが上書きされて、最初の割り込みの所へ戻れなくなります。
- **a0 を壊さない**（test3）。sigreturn もシステムコールなので、カーネルは戻り値を a0 に書きます。せっかく戻した a0 が、sigreturn の戻り値で上書きされないようにする必要があります。

## 4. 観測（この環境の Linux）

```sh
docker compose run --rm lab bash projects/p19-xv6_traps/examples/run_observe.sh
```

### 4.1 フレームポインタの鎖（arm64）

```
関数の番地: main 0xaaaae59309fc  a 0xaaaae59309e8  b 0xaaaae59309d4  c 0xaaaae59309c0  walk 0xaaaae59308a8
  fp 0xffffc3d77080  戻り先 0xaaaae59309cc
  fp 0xffffc3d770c0  戻り先 0xaaaae59309e0
  fp 0xffffc3d770d0  戻り先 0xaaaae59309f4
  fp 0xffffc3d770e0  戻り先 0xaaaae5930a40
  fp 0xffffc3d770f0  戻り先 0xffff91302f1c
  fp 0xffffc3d77210  戻り先 0x4bffff9130305c
  fp 0xffffc3d77220  戻り先 0x5faaaae59307b0
  glibc の backtrace: 0xaaaae5930918 0xaaaae59309cc 0xaaaae59309e0 0xaaaae59309f4 0xaaaae5930a40 0xffff91302f1c 0xffff9130305c 0xaaaae59307b0
----- gdb の bt（同じ所で止める）
#1  0x0000aaaae6cf09cc in c () at frames.c:35
#2  0x0000aaaae6cf09e0 in b () at frames.c:36
#3  0x0000aaaae6cf09f4 in a () at frames.c:37
#4  0x0000aaaae6cf0a40 in main () at frames.c:45
```

- 【観測】自分でたどった戻り先（…9cc・…9e0・…9f4・…a40）は、gdb の `bt` の #1〜#4 と下 3 桁が一致しました。上の桁が違うのは、gdb は別のプロセスとして起動し、番地のランダム化（ASLR）で置き場所が変わったためです。
- 【観測】戻り先は、各関数の先頭の番地より少し後ろです（c は 0x…9c0 から始まり、戻り先は 0x…9cc）。「c の中の、walk を呼んだ命令の次」だからです。
- 【観測】libc の中に入ると、戻り先の上の桁に余分なビットが付きました（`0x4bffff9130305c`）。glibc の `backtrace` は同じ所を `0xffff9130305c` と表示しています。arm64 の **ポインタ認証**（PAC。戻り先に署名を付けて、スタックの書き換えによる乗っ取りを防ぐ）で、libc が署名した戻り先を保存していると考えられます【推測（この libc が PAC 付きでビルドされていることは確かめていない）】。署名を外さずにたどると、このような番地になります。

### 4.2 CPU 時間の時計でハンドラーを呼ぶ（Linux のシグナル）

```
ハンドラーの呼び出し: 5 回
spin の番地 0xaaaab9290a68、割り込まれた pc 0xaaaab9290a98
割り込まれた sp 0xffffe7e1baa0、ハンドラーの fp 0xffffe7e1a830（差 4720 バイト = シグナルのフレーム）
ハンドラーの戻り先（lr） 0xffff7fced800
このプロセスの vdso: ffff7fced000-ffff7fcef000 r-xp 00000000 00:00 0                          [vdso]
----- strace: ハンドラーの後に rt_sigreturn が呼ばれる
--- SIGPROF {si_signo=SIGPROF, si_code=SI_KERNEL} ---
rt_sigreturn({mask=[]})                 = 0
--- SIGPROF {si_signo=SIGPROF, si_code=SI_KERNEL} ---
rt_sigreturn({mask=[]})                 = 1
```

- 【観測】割り込まれた pc（…a98）は、`spin` の中（…a68 から始まる）でした。xv6 で写しておく epc にあたります。
- 【観測】ハンドラーの箱は、割り込まれた sp より **4720 バイト下** にありました。Linux は、割り込まれた時点のレジスタを、xv6 のようにカーネルの中（struct proc）ではなく、**ユーザーのスタックに積んだシグナルのフレーム** に保存します（5 節のコード）。4720 バイトには、31 個の整数のレジスタのほか、浮動小数点・SIMD のレジスタも含まれます【推測（中身の内訳は数えていない）】。
- 【観測】ハンドラーの戻り先（lr）は、vdso（カーネルがどのプロセスにも対応させる小さなコードのページ）の中でした。ハンドラーが普通に `return` すると、vdso の中の sigtramp に戻り、そこが `rt_sigreturn` を呼びます。xv6 の課題では、ハンドラーが自分で `sigreturn()` を呼びますが、Linux はそれを自動にしています。
- 【観測】strace で見た `rt_sigreturn` の戻り値は 0、1 と変わりました。`rt_sigreturn` は、戻したレジスタの x0 をそのまま返すので（5 節）、割り込まれた時点で x0 にあった値が見えています。xv6 の test3（a0 を壊さない）と同じ問題を、Linux も同じ方法で解いています。

## 5. 実物を読む（Linux の arm64 のシグナルの配達と sigreturn）

Linux 7.0 の `arch/arm64/kernel/signal.c`（1728 行。取得は `examples/run_observe.sh` の 3）。

ハンドラーに切り替える（xv6 で epc を書き換えるところ）:

```c
static int setup_return(struct pt_regs *regs, struct ksignal *ksig,
			 struct rt_sigframe_user_layout *user, int usig)
{
	...
	if (ksig->ka.sa.sa_flags & SA_RESTORER)
		sigtramp = ksig->ka.sa.sa_restorer;
	else
		sigtramp = VDSO_SYMBOL(current->mm->context.vdso, sigtramp);
	...
	regs->regs[0] = usig;
	...
	regs->sp = (unsigned long)user->sigframe;
	regs->regs[29] = (unsigned long)&user->next_frame->fp;
	regs->regs[30] = (unsigned long)sigtramp;
	regs->pc = (unsigned long)ksig->ka.sa.sa_handler;
```

戻す（xv6 の sigreturn にあたる）:

```c
SYSCALL_DEFINE0(rt_sigreturn)
{
	...
	frame = (struct rt_sigframe __user *)regs->sp;

	if (!access_ok(frame, sizeof (*frame)))
		goto badframe;

	if (restore_sigframe(regs, frame, &ua_state))
		goto badframe;
	...
	return regs->regs[0];
```

```c
	for (i = 0; i < 31; i++)
		__get_user_error(regs->regs[i], &sf->uc.uc_mcontext.regs[i],
				 err);
	__get_user_error(regs->sp, &sf->uc.uc_mcontext.sp, err);
	__get_user_error(regs->pc, &sf->uc.uc_mcontext.pc, err);
```

| | xv6 の課題 | Linux（arm64） |
|---|---|---|
| 割り込まれたレジスタの保存先 | カーネルの中（struct proc） | ユーザーのスタック（シグナルのフレーム） |
| ハンドラーへの切り替え | epc をハンドラーの番地に | `regs->pc = sa_handler`、引数 x0 = シグナルの番号 |
| ハンドラーの後 | ハンドラーが `sigreturn()` を呼ぶ | lr（x30）を vdso の sigtramp にしておき、`return` で `rt_sigreturn` へ |
| 戻すときの a0（x0） | 戻した a0 を返す（test3） | `return regs->regs[0];` |
| 再入 | 実行中は呼ばない | 実行中は同じシグナルを止めておく（マスク。`sigaction` の既定）【推測（マスクの処理のコードは読んでいない）】 |

- ユーザーのスタックに保存すると、ユーザーがそれを書き換えられます。そのため Linux は、`rt_sigreturn` で読み戻すときに、番地が正しいか（`access_ok`）を確かめ、`pstate`（特権の状態）などに不正な値が入らないかも確かめます【推測（`restore_sigframe` の後半と、pstate の検査は読んでいない）】。悪用の手口として、偽のシグナルのフレームを積んで `rt_sigreturn` を呼ばせる「SROP」が知られています【推測（文献は読んでいない）】。
- ユーザーのスタックに保存する利点は、シグナルを入れ子にできることです（ハンドラーの中で別のシグナルが来ても、さらに下にフレームを積めばよい）。xv6 の課題の、写しが 1 つだけの設計では、入れ子はできません。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| トラップ | trap | 例外・割り込み・システムコールで、CPU がカーネルに切り替わること |
| trapframe | trap frame | カーネルに入るときに、ユーザーのレジスタを保存しておく箱 |
| フレームポインタ | frame pointer | 今の関数のスタックの箱の位置を指すレジスタ（RISC-V は s0、arm64 は x29） |
| 戻り先 | return address | 関数が終わったら戻る命令の番地（RISC-V は ra、arm64 は x30 = lr） |
| バックトレース | backtrace | フレームポインタや巻き戻しの表で、呼び出しの鎖を逆にたどったもの |
| シグナルのフレーム | signal frame | Linux がシグナルを配達するとき、ユーザーのスタックに積む、割り込まれた時点のレジスタ |
| vdso | virtual dynamic shared object | カーネルがどのプロセスにも対応させる小さなコードのページ（sigtramp・clock_gettime など） |
| ポインタ認証 | pointer authentication (PAC) | arm64 の、ポインタの上の桁に署名を付けて改ざんを見つける仕組み |
