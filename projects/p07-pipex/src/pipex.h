// 読む順番 1/5（全体の順番と依存は docs/pipex_basics.md の「読む順番」）
//   前に読む: docs/pipex_basics.md
//   次に読む: src/path.c
//   このファイルが使う: なし
//   このファイルを使う: src/ の全ファイル
//
// p07-pipex の型と関数の宣言。
#ifndef PIPEX_H
#define PIPEX_H

#include <sys/types.h>

// 実行するパイプラインの全体。main.c が引数から作る。
//
//   ./pipex in.txt "grep apple" "wc -l" out.txt
//            ^infile ^cmds[0]     ^cmds[1] ^outfile      cmd_count = 2
//
//   ./pipex here_doc EOF "cat" "wc -l" out.txt
//            ^here_doc = 1、limiter = "EOF"。入力は標準入力から EOF の行まで。outfile には追記する
typedef struct s_pipeline {
  const char *infile;   // here_doc のときは NULL
  const char *outfile;
  char **cmds;          // argv の中を指す（自分では確保しない）
  int cmd_count;
  int here_doc;
  const char *limiter;
  char **envp;          // main の第 3 引数。PATH を探し、execve にそのまま渡す
} t_pipeline;

// path.c: コマンドの名前から、実行するファイルのパスを決める。
// 見つかれば malloc したパスを返す。見つからなければ NULL を返し、*status に 127（ない）か 126（実行できない）を入れる。
char *find_command(const char *name, char **envp, int *status);

// child.c: 1 つのコマンドを、in_fd を標準入力、out_fd を標準出力にして実行する（子プロセスの中で呼ぶ。戻らない）。
void run_command(const t_pipeline *pl, int index, int in_fd, int out_fd, int *fds_to_close, int close_count);

// here_doc.c: 標準入力を LIMITER の行まで読み、書き込み用の fd に流す子プロセスを作る。読み取り用の fd を返す。
int start_here_doc(const char *limiter, pid_t *feeder_pid);

// エラーを "pipex: <what>: <why>" の 1 行にして、1 回の write で標準エラーに書く（child.c）。
void report_error(const char *what, const char *why);

#endif
