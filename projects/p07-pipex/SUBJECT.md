# p07-pipex: シェルのパイプとリダイレクトを自分で作る

42 の pipex を参考に独自に設計した課題（`docs/42_MAPPING.md`）。

## 目的

02-1 で観測したシェルの `a | b` の流れ（pipe → fork → dup2 → close → execve → wait）を自分で書き、fd の閉じ忘れ・コマンドが見つからない・権限がないときの終了コードを、bash と同じに扱えるようにする。p09-minishell の土台になる。

## 前提と依存

- 前提: 02-1（fork・exec・pipe・dup2・fd の引き継ぎ）
- 依存: p01-libft（`ft_split` で PATH とコマンドを分ける）、p02-ft_printf（エラーの表示）、p03-get_next_line（発展の here_doc）

## 仕様

`./pipex infile "cmd1 args" "cmd2 args" outfile` が、bash の `< infile cmd1 args | cmd2 args > outfile` と同じ結果になる。

- コマンドは空白で分ける（引用符は扱わない）。`/` を含まなければ、環境変数 `PATH` の各ディレクトリから探す
- 出力ファイルは作るか、中身を空にして書く（`O_CREAT | O_TRUNC`、0644）
- 終了コード: 最後のコマンドの終了コード。見つからなければ 127、実行権がなければ 126（bash と同じ）
- エラー（ファイルを開けない、コマンドが見つからない）は標準エラーに書き、bash と同じく残りの処理は続ける（infile を開けなくても cmd2 は動く）
- 発展: 3 つ以上のコマンド（`./pipex in c1 c2 c3 ... out`）、`./pipex here_doc LIMITER cmd1 cmd2 outfile`（`cmd1 << LIMITER | cmd2 >> outfile`）

### 使える関数

`open`、`close`、`read`、`write`、`malloc`、`free`、`perror`、`strerror`、`access`、`dup`、`dup2`、`execve`、`exit`、`fork`、`pipe`、`unlink`、`wait`、`waitpid`、p01〜p03 の関数。`system`・`popen`・`execvp`（PATH を自分で探さない）は使わない。

## 完了条件

- `make test` がすべて通る（発展は `make test-bonus`）
- 下の問いに答えられる

## テスト

`tests/run_tests.sh`。同じ引数で bash を実行し、出力ファイルの内容と終了コードを比べる。pipe の容量（64 KiB）を超える入力、入力ファイルがない・読めない、コマンドが見つからない（127）・実行権がない（126）、出力ファイルに書けない、cmd2 が先に終わる（SIGPIPE）、終わらない（書き込み側の閉じ忘れ）。

## 説明できるか

1. 親プロセスが pipe の両端を閉じ忘れると、どちらのコマンドが終わらなくなるか。02-1 の Investigate と同じ理由で説明する
2. 2 つの子プロセスを、1 つ目を wait してから 2 つ目を fork すると、大きな入力で何が起きるか（pipe の容量とデッドロック）
3. 終了コード 127 と 126 は、子プロセスのどの時点でどう決めているか。`execve` が戻ってきたら何をするか
4. `head -n 1` が先に終わったとき、`cat` はどうなるか（SIGPIPE、終了コード 141）。最後のコマンドの終了コードだけを返すのはなぜか
5. bash の `< infile` で infile が開けないとき、cmd1 は実行されるか。あなたの実装は同じ動作か

## 発展

- 02-1 の `strace -f` で、bash と自分の pipex のシステムコールの列を比べる
- 環境変数 PATH の探し方（空の要素はカレントディレクトリ）を POSIX の規定と照らす

## 参考

- man: `pipe(2)`、`dup2(2)`、`execve(2)`、`waitpid(2)`、`bash(1)` の Pipelines と EXIT STATUS
- xv6 の `user/sh.c`（パイプの実装）
