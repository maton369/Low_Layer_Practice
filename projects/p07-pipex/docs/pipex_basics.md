# pipex の入門（p07-pipex を読む前に）

シェルで `< in.txt grep apple | wc -l > out.txt` と打つと、シェルは裏で、pipe を作り、子プロセスを 2 つ作り、それぞれの標準入力・標準出力を付け替えて、grep と wc に置き換えます。pipex はそれを自分で書く課題です。02-1（fork・exec・pipe・fd の引き継ぎ）と、p43 の 6 節（pipe の閉じ忘れで止まる）が前提です。

## 読む順番

```
  0 docs/pipex_basics.md（この資料）
  1 src/pipex.h      パイプラインの型                    使う: なし
  2 src/path.c       コマンドの名前から実行するファイルを探す（PATH）   使う: p01-libft
  3 src/child.c      子プロセスの中で、fd を付け替えて execve する       使う: path.c、p01-libft
  4 src/here_doc.c   発展の here_doc（入力を流す子プロセス）            使う: p03-get_next_line、child.c
  5 src/main.c       pipe・fork・待つ、の全体                          使う: child.c、here_doc.c
```

## 1. fd の表と、付け替え

プロセスは、開いているファイルを **fd の表**（番号 → 行き先）で持っています。プログラムは「0 番から読む」「1 番に書く」とだけ書けばよく、0 番と 1 番がどこにつながっているかは知りません。

```
  子 1（grep apple）の fd の表          子 2（wc -l）の fd の表
  0 → in.txt                           0 → pipe の読む側
  1 → pipe の書く側 ──── pipe ────────> （ここから読む）
  2 → 端末（標準エラー）                 1 → out.txt
                                       2 → 端末
```

`dup2(a, b)` は「b を閉じて、a と同じ行き先にする」です。子の中で `dup2(pipe の書く側, 1)` とすると、grep が 1 番に書いたものが pipe に流れます。fd の表は fork で子に **写される** ので、親が作った pipe を子が使えます。そのかわり、要らない fd も全部写されるので、閉じ忘れると 2 節の問題が起きます。

## 2. 閉じ忘れると終わらない（SUBJECT.md の問い 1）

pipe の読む側に EOF（`read` が 0）が来るのは、**書く側を持っている fd が、どのプロセスにも 1 つもなくなったとき** だけです【環境（Linux の pipe。02-1 で xv6 の `pipeclose` を読んだ）】。

- 親が書く側を閉じ忘れる → wc は、親が書くかもしれないので、いつまでも待つ
- 子 2（wc）が自分の中の書く側を閉じ忘れる → wc は、自分が書くかもしれないので、自分を待つ

そのため、`main.c` の親は子を作るたびに渡した端を閉じ、`child.c` の子は dup2 の後に元の fd を全部閉じます。

## 3. 終了コード（SUBJECT.md の問い 3・4）

| 状況 | 終了コード | どこで決まるか |
|---|---|---|
| コマンドが見つからない | 127 | 子が `find_command` で探して見つからず、`exit(127)`（execve まで行かない） |
| 見つかったが実行できない | 126 | `access(パス, X_OK)` が EACCES。`exit(126)` |
| 入力ファイル・出力ファイルを開けない | 1 | 子が開こうとして失敗、`exit(1)`。ほかのコマンドは動く |
| シグナルで止められた | 128 + シグナルの番号 | 親が `waitpid` の結果で `WIFSIGNALED` を見て計算（SIGPIPE は 13 → 141） |
| パイプライン全体 | 最後のコマンドの終了コード | bash と同じ |

## 4. 観測の実演

```sh
docker compose run --rm lab bash projects/p07-pipex/examples/run_observe.sh
```

### 4.1 pipex と bash のシステムコールの列（strace -f）

`./pipex in.txt "grep apple" "wc -l" out.txt` と `bash -c '< in.txt grep apple | wc -l > out.txt'` を、`strace -f`（子プロセスも追う）で比べました（抜粋。`[番号]` はプロセス）。

```
pipex                                        bash
[11] pipe2([3, 4], 0) = 0                    [20] pipe2([3, 4], 0) = 0
[11] clone(...) = 12      ← 子 1             [20] clone(...) = 21
[11] clone(...) = 13      ← 子 2             [20] clone(...) = 22
[12] openat("in.txt", O_RDONLY)              [21] dup3(4, 1, 0) = 1
[12] dup3(5, 0, 0) = 0    ← in.txt → 0       [21] openat("in.txt", O_RDONLY)
[12] dup3(4, 1, 0) = 1    ← pipe → 1         [21] dup3(3, 0, 0) = 0
[13] openat("out.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644)
                                             [22] openat("out.txt", …, 0666)
[13] dup3(3, 0, 0) = 0                       [22] dup3(3, 1, 0) = 1
[13] dup3(4, 1, 0) = 1
[12] execve("/usr/bin/grep", ["grep", "apple"], …)   [21] execve("/usr/bin/grep", …)
[13] execve("/usr/bin/wc", ["wc", "-l"], …)          [22] execve("/usr/bin/wc", …)
[11] wait4(12, …) = 12                       [20] wait4(-1, …) = 21
[11] wait4(13, …) = 13                       [20] wait4(-1, …) = 22
```

【観測】読み取れること:

- 流れは同じです: pipe → 子を 2 つ作る → 子の中で開く・付け替える → execve → 親が待つ。
- **`fork` は `clone`、`dup2` は `dup3` として現れました**。この環境（aarch64 の Linux）には dup2 というシステムコールがなく、glibc の `dup2` が `dup3` を呼んでいます【環境】。`fork` も glibc の中で `clone` を呼んでいます。strace に出る名前は、C の関数名ではなくシステムコールの名前です。
- 子 1 の in.txt は fd 5 になりました（3 と 4 は pipe が使っている。open は空いている一番小さい番号を返す）。子 2 では、親が 4 を閉じた後に作られたので、out.txt が 4 になりました。
- 出力ファイルの権限: pipex は 0644、bash は 0666 を渡しました。bash は 0666 を渡し、実際の権限は umask（ふつう 022）で削られて 0644 になります【推測（umask は見ていない）】。
- 待ち方: pipex は子の番号を指定（`wait4(12)`）、bash は「どれかの子」（`wait4(-1)`）を、子がいなくなる（ECHILD）まで繰り返します。

### 4.2 終了コード

```
pipex: nosuchcmd123: command not found
pipex: cmd2 が見つからない → 127
pipex: ./noexec.sh: Permission denied
pipex: cmd2 に実行権がない → 126
pipex: nofile.txt: No such file or directory
pipex: 入力ファイルがない → 0、out.txt = still-runs      ← cmd1 は動かないが cmd2（echo）は動く
bash: yes | head -n 1 の PIPESTATUS → 141 0                ← yes は SIGPIPE（13）で止められた
pipex: yes | head -n 1 → 0                                ← 最後の head の終了コード
```

【観測】`yes | head -n 1` では、head が 1 行読んで終わると pipe の読む側がなくなり、yes の次の write で、カーネルが yes に SIGPIPE を送って止めました。最後のコマンドの終了コードだけを返すのは、前のコマンドが SIGPIPE で止まるのは「後ろが読み終えた」ふつうのことだからです（bash は各コマンドの値を `PIPESTATUS` に残す）。

一方、`cat big.txt | head -n 1`（58 万バイト）では、`PIPESTATUS` が `0 0` で、cat は SIGPIPE で止まりませんでした【観測】。シェルは SIGPIPE を無視していません（`SigIgn` に 13 番のビットがない）。head が読む側を閉じる前に cat が書き終えた、と考えられますが、pipe の容量（64 KiB）より大きいので、それだけでは説明できません。理由は確かめていません【未確認】。

## 5. 実物を読む

### 5.1 xv6 のシェル（`labs/xv6-riscv/user/sh.c` の `case PIPE`）

02-1 で使った xv6（MIT ライセンス）のシェルのパイプは、2 つのコマンドだけを扱う、一番小さな形です。

```c
  case PIPE:
    if (pipe(p) < 0) panic("pipe");
    if (fork1() == 0) {        // 左のコマンド
      close(1); dup(p[1]);     // 1 を閉じてから dup → 空いた一番小さい 1 番に p[1] が入る
      close(p[0]); close(p[1]);
      runcmd(pcmd->left);
    }
    if (fork1() == 0) {        // 右のコマンド
      close(0); dup(p[0]);
      close(p[0]); close(p[1]);
      runcmd(pcmd->right);
    }
    close(p[0]); close(p[1]);  // 親は両端を閉じる
    wait(0); wait(0);
```

xv6 には `dup2` がないので、「閉じてから `dup`（空いている一番小さい番号に複製）」で同じことをしています。`a | b | c` は、右側を再帰的に `b | c` のパイプとして扱います。

### 5.2 dash（`src/eval.c` の `evalpipe`、0.5.12）

Debian・Ubuntu の `/bin/sh` である dash の、n 個のコマンドのパイプです（取得は `labs/oss/dash-0.5.12/`。git.kernel.org から。GPL・BSD のライセンス）。

```c
	prevfd = -1;
	for (lp = n->npipe.cmdlist ; lp ; lp = lp->next) {
		pip[1] = -1;
		if (lp->next) {
			if (pipe(pip) < 0) { ... }            // 最後でなければ次への pipe
		}
		if (forkshell(jp, lp->n, n->npipe.backgnd) == 0) {   // 子
			if (pip[1] >= 0) close(pip[0]);
			if (prevfd > 0) { dup2(prevfd, 0); close(prevfd); }
			if (pip[1] > 1) { dup2(pip[1], 1); close(pip[1]); }
			evaltreenr(lp->n, flags);             // 戻らない
		}
		if (prevfd >= 0) close(prevfd);           // 親: 渡した端を閉じる
		prevfd = pip[0];
		close(pip[1]);
	}
	...
		status = waitforjob(jp);                  // 全部作ってから待つ
```

`main.c` のループ（`prev_read`・`next`）と同じ形です。違いは、子がリダイレクト（`< in.txt`）をこの後の `evaltreenr` の中で行うことと、待つのを「ジョブ」（パイプライン全体）単位で行うこと（`waitforjob`）です。どちらも「子を全部作ってから待つ」「親は渡した端を閉じる」を守っています。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| fd の表 | file descriptor table | プロセスごとの「番号 → 開いているファイル」の表。fork で子に写される |
| pipe | pipe | 一方の端に書いたバイトを、もう一方の端から読める、カーネルの中のバッファ（この環境では 64 KiB） |
| EOF | end of file | pipe では、書く側の fd がどこにもなくなったときに `read` が 0 を返すこと |
| SIGPIPE | — | 読む側がない pipe に書いたときに、カーネルが書いたプロセスに送るシグナル（13 番）。既定では止まる |
| umask | umask | ファイルを作るときに、権限から取り除くビット。0666 と umask 022 で 0644 |
