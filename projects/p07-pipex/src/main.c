// 読む順番 5/5（全体の順番と依存は docs/pipex_basics.md の「読む順番」）
//   前に読む: src/here_doc.c
//   次に読む: なし（p07 はここで終わり。次の課題は p08-minitalk）
//   このファイルが使う: src/child.c（run_command・report_error）、src/here_doc.c（start_here_doc）
//   このファイルを使う: なし（プログラムの入口）
//
// パイプラインの全体: コマンドごとに pipe を作り、fork して子にコマンドを実行させ、最後に全員を待つ。
//
//   ./pipex in.txt "grep apple" "wc -l" out.txt
//
//   親（pipex）
//    ├─ pipe(A)             A[0] 読む側、A[1] 書く側
//    ├─ fork → 子 1: 入力 in.txt、出力 A[1]   → execve("/usr/bin/grep", {"grep","apple"})
//    ├─ close(A[1])         親は書く側を閉じる（閉じないと、子 2 の wc に EOF が来ない）
//    ├─ fork → 子 2: 入力 A[0]、出力 out.txt  → execve("/usr/bin/wc", {"wc","-l"})
//    ├─ close(A[0])
//    └─ waitpid（子 1・子 2）→ 終了コードは最後のコマンド（wc）のもの
//
// 子を全部作ってから待つ。1 つ目を待ってから 2 つ目を作ると、1 つ目の出力が pipe の容量（64 KiB）を超えたとき、
// 誰も読まないので 1 つ目が書けずに止まり、待っている親も止まる（SUBJECT.md の問い 2）。
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libft.h"
#include "pipex.h"

static int parse_args(int argc, char **argv, char **envp, t_pipeline *pl) {
  // 引数からパイプラインを作る。形が合わなければ −1。
  //   ./pipex in.txt "grep apple" "wc -l" out.txt              → コマンド 2 つ
  //   ./pipex in.txt c1 c2 c3 c4 out.txt                        → コマンド 4 つ（発展）
  //   ./pipex here_doc EOF "cat" "wc -l" out.txt                → here_doc（発展）
  pl->envp = envp;
  pl->here_doc = argc >= 2 && ft_strncmp(argv[1], "here_doc", 9) == 0;
  int first_cmd = pl->here_doc ? 3 : 2;
  if (argc < first_cmd + 3) return -1;  // コマンドが 2 つ以上と、出力ファイル
  pl->infile = pl->here_doc ? NULL : argv[1];
  pl->limiter = pl->here_doc ? argv[2] : NULL;
  pl->cmds = argv + first_cmd;
  pl->cmd_count = argc - first_cmd - 1;
  pl->outfile = argv[argc - 1];
  return 0;
}

static int wait_all(pid_t *pids, int count, pid_t feeder) {
  // 全部の子を待ち、最後のコマンドの終了コードを返す。
  // シグナルで終わった子（例: cmd2 の head が先に終わり、cmd1 の cat が SIGPIPE で止まった）は 128 + シグナルの番号（bash と同じ）。
  //   wc -l が 0 で終わった → 0
  int last_status = 1;
  for (int i = 0; i < count; i++) {
    int status;
    if (pids[i] <= 0 || waitpid(pids[i], &status, 0) < 0) continue;
    if (i == count - 1) last_status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  }
  if (feeder > 0) waitpid(feeder, NULL, 0);
  return last_status;
}

int main(int argc, char **argv, char **envp) {
  // 以下の行ごとの例: ./pipex in.txt "grep apple" "wc -l" out.txt

  t_pipeline pl;
  if (parse_args(argc, argv, envp, &pl) != 0) {
    report_error("usage", "./pipex infile cmd1 cmd2 [cmd...] outfile | ./pipex here_doc LIMITER cmd1 cmd2 [cmd...] outfile");
    return 1;
  }

  // 子のプロセス番号を覚える箱。コマンド 2 つなら 2 個。
  pid_t *pids = malloc((size_t)pl.cmd_count * sizeof *pids);
  if (pids == NULL) return 1;

  // here_doc なら、入力を流す子（feeder）を先に作り、その読む側を 1 つ目のコマンドの入力にする。
  // ふつうは 1 つ目の子が自分で infile を開くので、ここでは −1（まだない）。
  pid_t feeder = 0;
  int prev_read = pl.here_doc ? start_here_doc(pl.limiter, &feeder) : -1;

  for (int i = 0; i < pl.cmd_count; i++) {
    // 最後のコマンド以外は、次のコマンドへつなぐ pipe を作る。
    //   i = 0: pipe → next = {5, 6}（例の番号。5 が読む側、6 が書く側）
    //   i = 1: 最後なので作らない（出力は子が outfile を開く）
    int next[2] = {-1, -1};
    if (i < pl.cmd_count - 1 && pipe(next) != 0) {
      report_error("pipe", strerror(errno));
      break;
    }

    // 子を作る。fork の戻り値は、子の中では 0、親の中では子のプロセス番号。
    pids[i] = fork();
    if (pids[i] < 0) {
      report_error("fork", strerror(errno));
      break;
    }
    if (pids[i] == 0) {
      // 子: 入力は前の pipe の読む側（1 つ目なら子が infile を開く）、出力は次の pipe の書く側（最後なら outfile）。
      // next[0]（次の pipe の読む側）は、この子は使わないので閉じる対象に渡す。
      int to_close[1] = {next[0]};
      free(pids);  // 子では使わない。exec の前に解放する（exec できずに exit するときの ASan のリーク検査のため）
      run_command(&pl, i, prev_read, next[1], to_close, 1);
    }

    // 親: 今の子に渡した fd は、親ではもう要らないので閉じる。
    //   前の pipe の読む側（今の子が読む）、次の pipe の書く側（今の子が書く）
    // 次の pipe の読む側は、次の子に渡すので残す。
    if (prev_read >= 0) close(prev_read);
    if (next[1] >= 0) close(next[1]);
    prev_read = next[0];
  }
  if (prev_read >= 0) close(prev_read);

  // 全員を待ち、最後のコマンドの終了コードで終わる。
  int status = wait_all(pids, pl.cmd_count, feeder);
  free(pids);
  return status;
}
