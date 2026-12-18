// 読む順番 4/5（全体の順番と依存は docs/pipex_basics.md の「読む順番」）
//   前に読む: src/child.c
//   次に読む: src/main.c
//   このファイルが使う: p03-get_next_line、p01-libft の ft_strlen・ft_strncmp、src/child.c（report_error）
//   このファイルを使う: src/main.c（start_here_doc）
//
// 発展の here_doc: ./pipex here_doc EOF "cat" "wc -l" out.txt は、bash の cat << EOF | wc -l >> out.txt と同じ。
// 標準入力を "EOF" の行まで読み、その内容を 1 つ目のコマンドの標準入力にする。
//
// 内容を流す役を、別の子プロセス（feeder）にする。親が先に全部を pipe に書こうとすると、
// pipe の容量（この環境では 64 KiB【環境】）を超えた所で、まだ誰も読んでいないので write が止まり、先へ進めない。
// feeder が書き、1 つ目のコマンドが同時に読めば、容量を超えても流れ続ける。
//
//   標準入力 ──> feeder ──pipe──> cat ──pipe──> wc -l ──> out.txt（追記）
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "get_next_line.h"
#include "libft.h"
#include "pipex.h"

static int is_limiter(const char *line, const char *limiter) {
  // line が「limiter + 改行」（または改行のない最後の行で limiter）と完全に一致するか。
  //   line "EOF\n"、limiter "EOF" → 1。line "EOFX\n" → 0
  size_t len = ft_strlen(limiter);
  return ft_strncmp(line, limiter, len) == 0 && (line[len] == '\n' || line[len] == '\0');
}

int start_here_doc(const char *limiter, pid_t *feeder_pid) {
  // 以下の行ごとの例: 標準入力が "one\ntwo\nEOF\nthree\n"、limiter = "EOF"

  // feeder が書き、1 つ目のコマンドが読む pipe。
  int fds[2];
  if (pipe(fds) != 0) {
    report_error("pipe", strerror(errno));
    return -1;
  }

  *feeder_pid = fork();
  if (*feeder_pid < 0) {
    report_error("fork", strerror(errno));
    close(fds[0]);
    close(fds[1]);
    return -1;
  }

  if (*feeder_pid == 0) {
    // feeder（子プロセス）。読む側は使わないので閉じる（自分が持っていると、EOF の判定には影響しないが、不要な参照になる）。
    close(fds[0]);

    // 1 行ずつ読み、limiter の行が来たら止める。それまでの行を pipe に書く。
    //   "one\n" → 書く、"two\n" → 書く、"EOF\n" → 止まる（"three\n" は読まない）
    char *line;
    while ((line = get_next_line(0)) != NULL && !is_limiter(line, limiter)) {
      if (write(fds[1], line, ft_strlen(line)) < 0) break;
      free(line);
    }
    free(line);

    // 書く側を閉じると、読む側（cat）に EOF が届く。get_next_line の持ち越し（"three\n" の分）は、
    // 標準入力を最後まで読まなかったので残る。exit の前に、残りを読み捨てて解放させる（ASan のリーク検査のため。p03 の 5.2 節）。
    close(fds[1]);
    while ((line = get_next_line(0)) != NULL) free(line);
    exit(0);
  }

  // 親。書く側は feeder だけが持てばよいので閉じる。読む側を返し、1 つ目のコマンドの標準入力にする。
  close(fds[1]);
  return fds[0];
}
