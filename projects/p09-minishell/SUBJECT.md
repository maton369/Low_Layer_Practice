# p09-minishell: 小さな bash を作る

42 の minishell を参考に独自に設計した課題（`docs/42_MAPPING.md`）。課題の重点は **プロセスの管理**（fork・pipe・リダイレクト・wait・シグナル）で、構文解析は簡単にしてある（`projects/README.md` の「課題の重点」）。

**状態: 解答あり**（入門: `docs/minishell_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き）。

## 目的

字句解析・構文解析・展開・実行の 4 つの段に分けてシェルを作り、bash の動きを仕様として読み解く。p07（pipex）のパイプを、組み込みコマンド・リダイレクトの順番・here document・終了コード・端末のシグナルと組み合わせる。

## 前提と依存

- 前提: p07-pipex（fork・pipe・dup2・execve）、p08（シグナル）、p23-supervisor（wait と終了コード、self-pipe）
- 依存: なし（C の標準ライブラリと POSIX だけ。readline も使わない）

## 仕様

```
minishell [スクリプトのファイル]
```

- ファイルを渡すと、その行を順に実行する（非対話）。渡さず、標準入力が端末なら、`minishell$ ` を出して 1 行ずつ読む（対話）
- 1 行が 1 つのパイプライン: `コマンド | コマンド | …`。各コマンドは、語とリダイレクト（`<`・`>`・`>>`・`<<`）の並び
- 引用符: `'…'` の中は何も解釈しない。`"…"` の中は `$` だけを展開する。閉じていない引用符は誤り（非対話なら 2 で終わる）
- 展開: `$NAME`（環境変数）、`$?`（直前の終了コード）。引用符の外の展開の結果は、空白で別の語に分ける
- here document: `<< 区切り`。区切りに引用符があれば、本文を展開しない
- 組み込みコマンド: `echo`（`-n`）、`cd`、`pwd`、`export`、`unset`、`env`、`exit`。パイプの中にない組み込みコマンドは、シェル自身の中で実行する
- 終了コード: コマンドが見つからない 127、実行できない 126、シグナル n で終わった 128 + n、構文エラー 2。パイプラインの終了コードは最後のコマンドのもの
- 対話のシグナル: Ctrl-C はプロンプトでは行を捨てて出し直し、子が動いていれば子だけを止める。Ctrl-\ はプロンプトでは何もしない。Ctrl-D（空の行）で終わる
- 非対話で構文エラーがあれば、残りを実行せずに 2 で終わる（bash と同じ）

### 範囲外【簡略化】

`;`・`&&`・`||`・`( )`・バックスラッシュ・`~`・ワイルドカード・`export` なしの代入（`X=1`）・ジョブ制御・行末の `|` で次の行に続けること。

### bash 5.3.9 に合わせたこと【観測】

この環境の bash は、`exit abc`・`exit 1 2`・`cd a b` で終わらずに 2 を返す（`tests/cases/09`・`13`）。古い bash と違う可能性がある。

### 使える関数

`read`・`write`・`open`・`close`・`fork`・`execve`・`waitpid`・`pipe`・`dup`・`dup2`・`chdir`・`getcwd`・`access`・`stat`・`unlink`・`mkstemp`・`lseek`・`isatty`・`sigaction`・`sigemptyset`・`strsignal`・`malloc` などの C の標準ライブラリ。

## 完了条件

- `make test` がすべて通る
- 下の問いに答えられる

## テスト

`tests/run_tests.sh`。`tests/cases/` の 22 のスクリプトを、それぞれ新しい空のディレクトリで bash と minishell に実行させ、標準出力・終了コード・作られたファイルを比べる（標準エラーは、bash が書いたときに minishell も書いたかだけを見る）。対話は `tests/interactive.py` が擬似端末の上で Ctrl-C・Ctrl-\・Ctrl-D を送って確かめる。

`make validate` はスターターで失敗することを、`tests/mutants.sh` は解答にわざと誤りを入れた 6 つの版がそれぞれ失敗することを確かめる。

## 説明できるか

1. 字句解析と構文解析を分ける理由。引用符の中の `|` は、どの段で区別しているか
2. 組み込みコマンドの `cd` を子プロセスで実行すると何が起きるか。`cd / | true` の後の `pwd` は何を出すか
3. Ctrl-C を押したとき、子が動いていればシェルは終わらず子だけが終わるのはなぜか。プロンプトで押したときは何が起きるか
4. パイプラインの親が pipe の書く側を閉じ忘れると、何が起きるか（`tests/mutants.sh` の 1 つ目）
5. `echo $X` と `echo "$X"` の違い（X="a   b"）。どの段で何が起きるか
6. here document の本文を、この解答は一時ファイルに、dash は pipe に書く。pipe だけだと何が困るか（`docs/minishell_basics.md` 5 節）

## 発展

- `;`・`&&`・`||` を足す（構文解析にリストの規則を足し、実行で終了コードを見る）
- 対話でジョブ制御（`setpgid`・`tcsetpgrp`。Ctrl-Z で止め、`fg` で戻す）

## 参考

- bash(1) の「SHELL GRAMMAR」「QUOTING」「EXPANSION」「REDIRECTION」、POSIX の「Shell Command Language」
- dash の `src/eval.c`（evalpipe。p07 で読んだ）、`src/redir.c`（openhere。この課題の 5 節）
