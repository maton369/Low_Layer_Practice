// 読む順番 3/5（全体の順番と依存は docs/pipex_basics.md の「読む順番」）
//   前に読む: src/path.c
//   次に読む: src/here_doc.c
//   このファイルが使う: src/path.c（find_command）、p01-libft の ft_split・ft_strjoin・ft_strlen
//   このファイルを使う: src/main.c（run_command・report_error）、src/here_doc.c（report_error）
//
// 子プロセスの中で 1 つのコマンドを準備して execve する。戻らない（execve が成功すれば、このプロセスはそのコマンドになる）。
//
//   例: ./pipex in.txt "grep apple" "wc -l" out.txt の 1 つ目のコマンド（index 0）
//
//   fd   子プロセスの中（dup2 の後）
//   0    in.txt を開いた fd の複製         ← grep が標準入力として読む
//   1    pipe の書く側の複製               ← grep の出力は pipe へ（2 つ目のコマンドの wc が読む）
//   2    親から引き継いだ標準エラー
//   それ以外の pipe の fd は全部閉じる（閉じ忘れると、読む側に EOF が来なくなる。02-1、p43 の 6 節）
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "libft.h"
#include "pipex.h"

void report_error(const char *what, const char *why) {
  // "pipex: what: why\n" を 1 つの文字列にしてから 1 回で書く。部品ごとに書くと、ほかのプロセスの出力と
  // 行が混ざりうる（p04 の観測で、エラーの文が 5 回の write に分かれていたことの改善）。
  char *a = ft_strjoin("pipex: ", what);
  char *b = a != NULL ? ft_strjoin(a, ": ") : NULL;
  char *c = b != NULL ? ft_strjoin(b, why) : NULL;
  char *line = c != NULL ? ft_strjoin(c, "\n") : NULL;
  if (line != NULL && write(2, line, ft_strlen(line)) < 0) {
    // 標準エラーにも書けないときは、伝える手段がない。
  }
  free(a);
  free(b);
  free(c);
  free(line);
}

static void free_words(char **words) {
  for (int i = 0; words != NULL && words[i] != NULL; i++) free(words[i]);
  free(words);
}

static int open_redirect(const t_pipeline *pl, int index, int *in_fd, int *out_fd) {
  // 最初のコマンドなら入力ファイルを、最後のコマンドなら出力ファイルを、この子プロセスの中で開く。
  // 開けなければエラーを書いて −1（bash の "< infile cmd1" でも、開けないと cmd1 は実行されず、終了コードは 1）。
  //
  //   index 0（"grep apple"）: in.txt を読み取り用に開く → *in_fd = 3
  //   最後（"wc -l"）: out.txt を書き込み用に作る（O_TRUNC で中身を空に、here_doc なら O_APPEND で追記）
  if (index == 0 && !pl->here_doc) {
    *in_fd = open(pl->infile, O_RDONLY);
    if (*in_fd < 0) {
      report_error(pl->infile, strerror(errno));
      return -1;
    }
  }
  if (index == pl->cmd_count - 1) {
    int mode = O_WRONLY | O_CREAT | (pl->here_doc ? O_APPEND : O_TRUNC);
    *out_fd = open(pl->outfile, mode, 0644);
    if (*out_fd < 0) {
      report_error(pl->outfile, strerror(errno));
      return -1;
    }
  }
  return 0;
}

void run_command(const t_pipeline *pl, int index, int in_fd, int out_fd, int *fds_to_close, int close_count) {
  // 以下の行ごとの例: index 0、コマンド "grep apple"、in_fd は使わない（入力ファイルをここで開く）、out_fd = pipe の書く側（4）

  // 1. 入力・出力のファイルを開く。失敗したらコマンドを実行せず、終了コード 1。
  if (open_redirect(pl, index, &in_fd, &out_fd) != 0) exit(1);

  // 2. 標準入力（0）と標準出力（1）を付け替える。dup2(a, b) は「b を閉じて、a と同じ行き先にする」。
  //    in.txt（3）→ 0、pipe の書く側（4）→ 1
  if (dup2(in_fd, 0) < 0 || dup2(out_fd, 1) < 0) {
    report_error("dup2", strerror(errno));
    exit(1);
  }

  // 3. 元の fd と、親から引き継いだほかの pipe の fd を全部閉じる。0 と 1 に複製したので、元はもう要らない。
  //    閉じ忘れた書く側があると、読む側のコマンドは EOF を受け取れず、終わらない。
  if (in_fd > 2) close(in_fd);
  if (out_fd > 2) close(out_fd);
  for (int i = 0; i < close_count; i++)
    if (fds_to_close[i] > 2) close(fds_to_close[i]);

  // 4. コマンドの文字列を空白で分ける。"grep apple" → {"grep", "apple", NULL}（引用符は扱わない仕様）
  char **words = ft_split(pl->cmds[index], ' ');
  if (words == NULL) exit(1);

  // 5. 実行するファイルを探す。"grep" → "/usr/bin/grep"。見つからなければ 127、実行できなければ 126。
  int status;
  char *path = find_command(words[0], pl->envp, &status);
  if (path == NULL) {
    report_error(words[0] != NULL ? words[0] : "", status == 127 ? "command not found" : "Permission denied");
    // exit の前に解放する。この子プロセスも ASan の付いたプログラムなので、終わるときにリークの検査が動き、
    // リークがあると終了コードを書き換えてしまう（127 のはずが別の値になる）。
    free_words(words);
    exit(status);
  }

  // 6. 実行する。成功すれば戻らない（このプロセスの中身が /usr/bin/grep に置き換わる。開いている fd 0・1・2 はそのまま）。
  //    envp を渡すので、grep にも同じ環境変数が見える。
  execve(path, words, pl->envp);

  // 7. ここに来たら execve が失敗した（実行できる形式でない、など）。理由を書いて 126。
  report_error(words[0], strerror(errno));
  free(path);
  free_words(words);
  exit(126);
}
