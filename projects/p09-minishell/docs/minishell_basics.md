# 小さなシェルの入門（p09-minishell）

シェルは、1 行を読み、意味の単位に分け、`$` などを展開し、子プロセスを起動して待つ、を繰り返すプログラムです。この課題では、それを C の 10 ファイルで作りました。重点はプロセスの管理で、構文解析は簡単にしてあります（`SUBJECT.md` の「範囲外」）。

結果（2026-12-18）:

- `make test` 23/23（2 回続けて）。bash との比較 22 ケースと、擬似端末での対話 1 つです。
- `make validate` OK。
- `tests/mutants.sh`: わざと誤りを入れた 6 つの版は、どれも失敗しました。

## 読む順番

```
  0 docs/minishell_basics.md（この資料）
  1 前提: p07 の docs/pipex_basics.md（fd の表・dup2・pipe）、p08 の docs/signal_basics.md、p23 の docs/supervisor_basics.md
  2 src/minishell.h    段の間で渡す型（ファイルの先頭に、4 つの段の図）
  3 src/input.c        1 行を読む（Ctrl-C の EINTR）
  4 src/lexer.c        字句解析
  5 src/parser.c       構文解析と here document の本文
  6 src/expand.c       展開（$、引用符、単語分割）
  7 src/env.c          環境変数
  8 src/builtins.c     組み込みコマンド
  9 src/signals.c      シグナルの 3 つの場面
 10 src/exec.c         実行（パイプ・リダイレクト・execve・wait）
 11 src/main.c         1 行ごとのループ
 12 tests/run_tests.sh → tests/cases/ → tests/interactive.py → tests/mutants.sh → examples/run_observe.sh
```

## 1. 4 つの段

```mermaid
flowchart LR
  L["1 行<br/>echo &quot;$HOME&quot; &gt; out | wc"] --> X["字句解析<br/>[echo] [&quot;$HOME&quot;] [&gt;] [out] [|] [wc]"]
  X --> P["構文解析<br/>cmd0: words {echo, &quot;$HOME&quot;}, redirs {&gt; out}<br/>cmd1: words {wc}"]
  P --> E["展開（実行の直前）<br/>argv {echo, /root}"]
  E --> R["実行<br/>pipe・fork・dup2・execve・wait"]
```

段に分ける理由は、**文字の意味が、前後の文脈で決まる** からです。

- `"a | b"` の `|` は、引用符の中なのでパイプではありません。字句解析で引用符の範囲を決めておけば、構文解析は「`|` の字句」だけを見ればよくなります。
- 引用符を外すのは展開の段です。`$X` と `"$X"` の違い（空白で分けるか）は、引用符が残っていないと決められません。

```
  X="a   b" のとき
  展開前の語   結果の引数                   理由
  $X           "a"、"b"                    引用符の外の展開の結果は、空白で分ける（単語分割）
  "$X"         "a   b"                     " の中は分けない
  '$X'         "$X"                        ' の中は展開しない
  ""           ""（空の引数が 1 つ）         引用符があれば、空でも引数になる
  $UNSET       （なし）                     値が空で引用符もないので、引数が消える
```

## 2. 実行: パイプと fd

p07 の pipex と同じ形です。前のコマンドの pipe の読む側を、次のコマンドの fd 0 にします。

```
  echo hi | cat | wc -c

  シェル
   ├─ pipe p0 ─ fork ─> 子 0: fd 1 = p0 の書く側             → execve echo
   ├─ pipe p1 ─ fork ─> 子 1: fd 0 = p0 の読む側、fd 1 = p1 の書く側 → execve cat
   └─        ─ fork ─> 子 2: fd 0 = p1 の読む側              → execve wc
   親は、子に渡した端を順に閉じ、3 つの子を待つ。$? は子 2（wc）の終わり方
```

**親が pipe の書く側を閉じ忘れると、止まります**。読む側（cat）は、書く側を持っているプロセスが 1 つでも残っている限り、ファイルの終わり（read が 0）を受け取れないからです。【観測】`tests/mutants.sh` で親の `close` を 1 行消すと、パイプを使う 7 つのケースが、10 秒の制限で打ち切られて失敗しました（終了コード 124）。

### 組み込みコマンドは、どこで実行するか

`cd`・`export`・`unset`・`exit` は、シェル自身の状態（今のディレクトリ・環境変数・終わるか）を変えます。子プロセスで実行すると、変わるのは子の状態だけで、子が終わると消えます。

- パイプのない組み込みコマンドは、fork せずにシェルの中で実行します。リダイレクト（`export > f`）は、シェル自身の fd 1 を差し替えるので、元の fd を `dup` で取っておき、終わったら戻します。
- パイプの中の組み込みコマンドは、子で実行します。`cd / | true` の後でも、シェルの今のディレクトリは変わりません（bash も同じ。`tests/cases/09-cd-pwd.sh` の最後）。
- 【観測】`tests/mutants.sh` で「組み込みをいつも子で実行する」にすると、6 つのケースが失敗しました。

## 3. 端末のシグナル

端末で Ctrl-C を押すと、カーネルの端末の層（line discipline）が SIGINT を、端末の **前面のプロセスグループ** の全員に送ります。このシェルはジョブ制御をしないので、シェルと子は同じグループにいて、両方に届きます。

| 場面 | Ctrl-C（SIGINT） | Ctrl-\（SIGQUIT） |
|---|---|---|
| プロンプトで待つ | ハンドラが印を立てる → read が EINTR → 行を捨てて出し直す。`$?` = 130 | 無視 |
| 子を待つ | シェルは無視。子は既定の動作で終わる。`$?` = 130 | シェルは無視。子は終わる。`$?` = 131 |
| 子の中（exec の前） | 既定に戻す | 既定に戻す |

- 無視（`SIG_IGN`）は exec の後も引き継がれます【仕様（execve(2)）】。子で既定に戻さないと、シェルが起動したコマンドが Ctrl-C で止まらなくなります。【観測】`tests/mutants.sh` でこの 1 行を消すと、対話のテストが失敗しました。
- プロンプトのハンドラに `SA_RESTART` を付けないのは、read を EINTR で戻らせるためです。付けると、read はカーネルの中でやり直され、打ちかけの行が残ります。

## 4. 比べるテスト（差分テスト）

仕様を文章で全部書く代わりに、**bash の動きそのものを仕様にする** テストです。

```
  tests/cases/06-redir.sh ──> bash      （空のディレクトリ、決まった環境）─> 標準出力・終了コード・作られたファイル ─┐
                          └─> minishell （同じパス、同じ環境）          ─> 標準出力・終了コード・作られたファイル ─┴─ 比べる
```

- 2 つは同じパス（`$work/run`）で順に動かします。最初は別のディレクトリで動かしていて、`$HOME` を表示するケースが、パスの違いだけで失敗しました。
- 標準エラーの文言（`bash: line 3: …` と `minishell: …`）は比べません。bash が何か書いたときに、minishell も何か書いたかだけを見ます。
- 比べて初めて分かった bash 5.3.9 の動き【観測】:
  - `exit abc`・`exit 1 2`・`cd a b` は、終わらずに 2 を返して次の行に進みました。スクリプトでも、`bash -c` でも、対話でも同じでした。
  - 子が SIGTERM で終わると「Terminated」を書きます。SIGINT と SIGPIPE では書きません。
  - 起動時に `PWD`・`OLDPWD`・`SHLVL`・`_` を自分で作ります（`export` の一覧そのものは比べられない）。

## 5. 観測と実物（strace で 3 つのシェルを比べる）

```sh
docker compose run --rm lab bash projects/p09-minishell/examples/run_observe.sh
```

### 5.1 here document の置き場所

```
--- minishell（子の中）
openat(AT_FDCWD, "/tmp/minishell-heredoc-2YnLce", O_RDWR|O_CREAT|O_EXCL, 0600) = 4
dup3(4, 0, 0)                     = 0
execve("/usr/bin/cat", ["cat"], …)
--- bash（子の中）
pipe2([3, 4], 0)                  = 0
dup3(3, 0, 0)                     = 0
execve("/usr/bin/cat", ["cat"], …)
--- dash（親の中で pipe を作ってから、子を起動）
pipe2([3, 4], 0)                  = 0
dup3(3, 0, 0)                     = 0
clone(child_stack=0x…, flags=CLONE_VM|CLONE_VFORK|SIGCHLD …)
execve("/usr/bin/cat", ["cat"], …)
```

【観測】3 つとも置き場所が違いました。minishell は一時ファイル、bash と dash は pipe でした。

dash 0.5.13.6 の `src/redir.c`（`labs/oss/dash.git`。p44 で取得）:

```c
	len = strlen(p);
	memfd = sh_pipe(pip, len > PIPESIZE);

	if (memfd || len <= PIPESIZE) {
		xwrite(pip[1], p, len);
		lseek(pip[1], 0, SEEK_SET);
		goto out;
	}

	if (forkshell((struct job *)NULL, (union node *)NULL, FORK_NOJOB) == 0) {
		...
		xwrite(pip[1], p, len);
		_exit(0);
	}
```

```c
int sh_pipe(int pip[2], int memfd)
{
	if (memfd) {
		pip[0] = USE_MEMFD_CREATE ? memfd_create("dash", 0) : -1;
```

- 本文が pipe の容量（`PIPESIZE`）以下なら、pipe に書いてから読ませます。容量より大きいと、誰も読んでいないうちに書き込みが一杯になって止まるからです。
- 大きい本文は、`memfd_create`（名前のない、メモリの上のファイル）に書きます。それが使えなければ、本文を書くための子を fork して、pipe に書かせます（読む側と同時に動くので、一杯で止まらない）。
- この解答の「`mkstemp` で作り、すぐ `unlink` した一時ファイル」は、`memfd_create` に近い方法です。どの大きさでも同じ方法で済みますが、`/tmp` に書けないと失敗します。

### 5.2 dash は vfork を使う

【観測】dash は、単純なコマンドの子を `CLONE_VM|CLONE_VFORK` で起動していました（上の here document の例）。これは vfork です。親のメモリを写さず、子が execve するまで親を止めておく方法です。p44 で `git log -S'vfork('` で見つけた、2018 年の「eval: Add vfork support」がこれです。minishell と bash は、ふつうの fork（`CLONE_VM` なし）でした。

### 5.3 組み込みコマンドのリダイレクト

```
--- minishell
openat(AT_FDCWD, "f", O_WRONLY|O_CREAT|O_TRUNC, 0644) = 6     ← 観測のときの値。この後 0666 に直した
dup3(6, 1, 0)                     = 1
dup3(5, 1, 0)                     = 1                         ← 取っておいた元の fd 1 を戻す
--- bash
openat(AT_FDCWD, "f", O_WRONLY|O_CREAT|O_TRUNC, 0666) = 3
dup3(3, 1, 0)                     = 1
dup3(10, 1, 0)                    = 1
```

- 【観測】3 つとも、2 節の「取っておいて、差し替えて、戻す」でした（bash は fd 10、dash は fd 11 に取っておく）。
- 【観測】ファイルを作るときの権限は、bash と dash が 0666、minishell が 0644 でした。0666 にすると、実際の権限は umask（ふつうは 022 なので 0644）で決まります。minishell の決め打ちでは、umask が 0 の人に bash と違う権限のファイルを作ってしまうので、0666 に直しました。テストでは見つからなかった違いです（テストの環境の umask では、どちらも 0644 になる）。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| 字句解析 | lexical analysis | 文字の並びを、語と演算子の並びに分ける |
| 構文解析 | parsing | 字句の並びを、文法に従って構造（コマンド・パイプライン）にする |
| 単語分割 | word splitting | 引用符の外の展開の結果を、空白で別の引数に分ける |
| here document | here document | `<<` の後の行を、区切りの行まで標準入力として渡す |
| 前面のプロセスグループ | foreground process group | 端末のキー（Ctrl-C など）のシグナルを受けるプロセスの組 |
| 差分テスト | differential testing | 同じ入力を 2 つの実装に与えて、結果を比べるテスト |
| memfd | memfd_create | 名前のない、メモリの上のファイルを作る Linux のシステムコール |
