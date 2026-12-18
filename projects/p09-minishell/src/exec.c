// 読む順番 9/10
//   前に読む: src/signals.c
//   次に読む: src/main.c
//   このファイルが使う: src/expand.c、src/builtins.c、src/signals.c、pipe・fork・dup2・execve・waitpid（POSIX）
//   このファイルを使う: src/main.c
//
// パイプラインを実行する。p07-pipex の解答と同じ形（前の pipe の読む側を次の子の fd 0 にする）に、
// 組み込みコマンド・リダイレクトの順番・here document・終了コードの扱いを足したもの。
//
//   例: cat < in | grep a > out（コマンド 2 つ）
//
//   シェル ──fork──> 子 0: fd 0 ← in（< in）、fd 1 → pipe の書く側 → execve cat
//         └─fork──> 子 1: fd 0 ← pipe の読む側、fd 1 → out（> out）→ execve grep
//   シェルは pipe の両端を閉じ、2 つの子を待つ。$? は最後の子（grep）の終了コード
//
// 組み込みコマンドが 1 つだけのとき（例: cd /tmp、export A=1 > f）は fork せず、シェル自身で実行する。
// パイプの中の組み込みコマンドは子で実行する（bash も同じ。"cd / | true" はシェルの今のディレクトリを変えない）。
#define _POSIX_C_SOURCE 200809L
// WCOREDUMP（core を出して終わったか）は POSIX の規格になく、glibc では _DEFAULT_SOURCE で見える【環境（glibc の sys/wait.h）】。
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "minishell.h"

static int open_heredoc(struct shell *sh, const struct redir *r) {
  // here document の本文を一時ファイルに書き、読むための fd を返す。失敗で −1。
  // pipe でなく一時ファイルにするのは、本文が pipe の容量（この環境では 64 KB【推測】）を超えると、
  // 読む人がいないまま書き込みで止まるため。ファイルは開いたまま名前を消す（unlink）ので、閉じれば消える。
  //
  //   例: 本文 "$HOME\n"、展開あり → ファイルの中身 "/root\n"、fd を先頭に戻して返す
  char path[] = "/tmp/minishell-heredoc-XXXXXX";
  int fd = mkstemp(path);
  if (fd < 0) {
    dprintf(2, "minishell: here-document: %s\n", strerror(errno));
    return -1;
  }
  unlink(path);
  const char *body = r->heredoc_body;
  while (*body != '\0') {
    // 1 行ずつ（展開するなら展開して）書く。
    const char *newline = strchr(body, '\n');
    size_t length = newline != NULL ? (size_t)(newline - body) + 1 : strlen(body);
    char *line = strndup(body, length);
    char *text = line;
    if (line != NULL && r->heredoc_expand) text = expand_heredoc_line(sh, line);
    if (text == NULL || write(fd, text, strlen(text)) < 0) {
      if (text != line) free(text);
      free(line);
      close(fd);
      return -1;
    }
    if (text != line) free(text);
    free(line);
    body += length;
  }
  lseek(fd, 0, SEEK_SET);
  return fd;
}

static int apply_redirections(struct shell *sh, const struct command *cmd) {
  // リダイレクトを、書かれた順に fd 0・1 に当てる。成功で 0。開けなければエラーを書いて −1。
  // 順番が意味を持つ: "echo a > f1 > f2" は f1 を作って空のまま、f2 に書く（後のものが勝つ。bash と同じ）。
  //
  //   例: > out、< in の順
  //   fd   前              > out の後          < in の後
  //   0    端末            端末                in（O_RDONLY）
  //   1    端末            out（作り直す）      out
  for (size_t i = 0; i < cmd->redir_count; i++) {
    const struct redir *r = &cmd->redirs[i];
    int fd;
    int target_fd = (r->kind == REDIR_IN || r->kind == REDIR_HEREDOC) ? STDIN_FILENO : STDOUT_FILENO;
    if (r->kind == REDIR_HEREDOC) {
      fd = open_heredoc(sh, r);
    } else {
      char *name = expand_redirect_target(sh, r->target);
      if (name == NULL) return -1;
      int flags = r->kind == REDIR_IN ? O_RDONLY
                : r->kind == REDIR_OUT ? O_WRONLY | O_CREAT | O_TRUNC
                                       : O_WRONLY | O_CREAT | O_APPEND;
      // 作るときの権限は 0666 にして、umask（ファイルを作るときに外す権限。ふつうは 022）に決めさせる。
      // 0644 と決め打ちすると、umask を 0 にした人に、bash と違う権限のファイルを作ってしまう。
      // 【観測（examples/run_observe.sh の 3。bash と dash は 0666 で openat していた）】
      fd = open(name, flags, 0666);
      if (fd < 0) dprintf(2, "minishell: %s: %s\n", name, strerror(errno));
      free(name);
    }
    if (fd < 0) return -1;
    // dup2: target_fd を閉じ、fd と同じ開いたファイルを指すようにする（02-1 の fd の表）。元の fd は要らないので閉じる。
    dup2(fd, target_fd);
    close(fd);
  }
  return 0;
}

static char *find_in_path(struct shell *sh, const char *name) {
  // コマンドの名前から、実行するファイルのパスを決める（malloc）。見つからなければ NULL。
  //   '/' を含む名前（./a.out、/bin/ls）: そのまま使う
  //   PATH がない: そのまま使う（bash も、今のディレクトリの名前として試し、"No such file or directory" になる）
  //   それ以外: PATH を ':' で区切り、"ディレクトリ/名前" が実行できる最初のものを使う
  //
  //   例: name "ls"、PATH "/usr/bin:/bin"
  //   回 | 候補          | access(X_OK)
  //   1  | /usr/bin/ls   | 0（実行できる）→ これを返す
  if (strchr(name, '/') != NULL) return strdup(name);
  const char *path = env_get(sh, "PATH");
  if (path == NULL) return strdup(name);
  while (*path != '\0') {
    const char *colon = strchr(path, ':');
    size_t length = colon != NULL ? (size_t)(colon - path) : strlen(path);
    if (length > 0) {
      char *dir = strndup(path, length);
      char *with_slash = dir != NULL ? string_join(dir, "/") : NULL;
      char *candidate = with_slash != NULL ? string_join(with_slash, name) : NULL;
      free(dir);
      free(with_slash);
      if (candidate != NULL && access(candidate, X_OK) == 0) return candidate;
      free(candidate);
    }
    path += length;
    if (*path == ':') path++;
  }
  return NULL;
}

static char **exported_env(struct shell *sh) {
  // execve に渡す環境: 値のある項目だけ（値のない export の "B" は渡さない）。文字列は sh->env のものを指す（写さない）。
  char **list = malloc((sh->env_count + 1) * sizeof *list);
  if (list == NULL) return NULL;
  size_t count = 0;
  for (size_t i = 0; i < sh->env_count; i++)
    if (strchr(sh->env[i], '=') != NULL) list[count++] = sh->env[i];
  list[count] = NULL;
  return list;
}

static void exec_external(struct shell *sh, char **argv) {
  // 子の中で呼ぶ。プログラムに置き換わる（戻らない）。失敗したら、bash と同じ終了コードで終わる。
  //   見つからない（PATH の中にない）          → 127 "command not found"
  //   ファイルがない（./nofile、PATH なし）     → 127 "No such file or directory"
  //   ディレクトリ・実行の権限がない            → 126
  char *path = find_in_path(sh, argv[0]);
  if (path == NULL) {
    dprintf(2, "minishell: %s: command not found\n", argv[0]);
    _exit(127);
  }
  struct stat info;
  if (stat(path, &info) == 0 && S_ISDIR(info.st_mode)) {
    dprintf(2, "minishell: %s: Is a directory\n", argv[0]);
    _exit(126);
  }
  char **envp = exported_env(sh);
  // ここでカーネルに処理が移る。成功すると、このプロセスのメモリは新しいプログラムに置き換わり、戻らない。
  execve(path, argv, envp);
  int saved = errno;
  dprintf(2, "minishell: %s: %s\n", argv[0], strerror(saved));
  _exit(saved == ENOENT ? 127 : 126);
}

static void run_in_child(struct shell *sh, const struct command *cmd) {
  // 子の中: シグナルを既定に戻し、リダイレクトを当て、展開して、組み込みかプログラムを実行して終わる。
  // exit ではなく _exit で終わる。exit は親から写した stdio のバッファや atexit の処理を走らせてしまう（p23）。
  signals_for_child();
  if (apply_redirections(sh, cmd) != 0) _exit(1);
  char **argv = expand_words(sh, cmd->words, cmd->word_count);
  if (argv == NULL) _exit(1);
  // リダイレクトだけのコマンド（"> f"）や、展開で全部消えたコマンド（"$UNSET"）は、何もせず成功。
  if (argv[0] == NULL) _exit(0);
  if (is_builtin(argv[0])) _exit(run_builtin(sh, argv));
  exec_external(sh, argv);
}

static int status_from_wait(struct shell *sh, int wait_status) {
  // waitpid の状態を $? の値にする。シグナルで終わったら 128 + 番号で、bash と同じく、何で終わったかを書く。
  //   例: exit(3) → 3
  //       SIGTERM（15）で終わった → "Terminated" を書いて 143
  //       Ctrl-C（SIGINT = 2）で終わった → 130（対話なら改行だけを書く。bash も、SIGINT と SIGPIPE では説明を書かない）
  if (WIFEXITED(wait_status)) return WEXITSTATUS(wait_status);
  if (WIFSIGNALED(wait_status)) {
    int signo = WTERMSIG(wait_status);
    if (signo == SIGINT) {
      if (sh->in.interactive) dprintf(2, "\n");
    } else if (signo == SIGQUIT) {
      dprintf(2, "Quit%s\n", WCOREDUMP(wait_status) ? " (core dumped)" : "");
    } else if (signo != SIGPIPE) {
      // strsignal: 番号の説明の文字列（"Terminated" など）【仕様（POSIX 2008）】
      dprintf(2, "%s\n", strsignal(signo));
    }
    return 128 + signo;
  }
  return 1;
}

static void run_builtin_in_shell(struct shell *sh, const struct command *cmd) {
  // 組み込みコマンド 1 つを、fork せずにシェルの中で実行する。リダイレクトはシェル自身の fd 0・1 を差し替えるので、
  // 先に元の fd を dup で取っておき、終わったら戻す。
  //
  //   例: export A=1 > f
  //   fd   前      取っておく            > f の後     戻した後
  //   0    端末    10 → 端末（dup）      端末         端末
  //   1    端末    11 → 端末（dup）      f            端末（dup2(11, 1)）
  int saved_in = dup(STDIN_FILENO);
  int saved_out = dup(STDOUT_FILENO);
  char **argv = NULL;
  if (apply_redirections(sh, cmd) != 0) {
    sh->last_status = 1;
  } else if ((argv = expand_words(sh, cmd->words, cmd->word_count)) == NULL) {
    sh->last_status = 1;
  } else {
    sh->last_status = run_builtin(sh, argv);
  }
  free_strings(argv);
  dup2(saved_in, STDIN_FILENO);
  dup2(saved_out, STDOUT_FILENO);
  close(saved_in);
  close(saved_out);
}

static int is_single_builtin(struct shell *sh, const struct pipeline *pipeline) {
  // 1 つだけのコマンドで、最初の語を展開すると組み込みコマンドの名前になるか。
  if (pipeline->count != 1 || pipeline->commands[0].word_count == 0) return 0;
  char **argv = expand_words(sh, pipeline->commands[0].words, pipeline->commands[0].word_count);
  int builtin = argv != NULL && argv[0] != NULL && is_builtin(argv[0]);
  free_strings(argv);
  return builtin;
}

void execute_pipeline(struct shell *sh, struct pipeline *pipeline) {
  // パイプラインを実行し、sh->last_status に最後のコマンドの終了コードを入れる。
  //
  // 例: printf 'b\na\n' | sort | head -1（3 つ）
  //   i | pipe を作る | 子の fd 0           | 子の fd 1        | 親が閉じる
  //   0 | p0          | （シェルと同じ）     | p0 の書く側      | p0 の書く側
  //   1 | p1          | p0 の読む側          | p1 の書く側      | p0 の読む側、p1 の書く側
  //   2 | なし        | p1 の読む側          | （シェルと同じ）  | p1 の読む側
  //   待つ: 3 つの子を全部 waitpid。$? は子 2（head）の終わり方
  if (pipeline->count == 0) return;
  if (is_single_builtin(sh, pipeline)) {
    run_builtin_in_shell(sh, &pipeline->commands[0]);
    return;
  }

  pid_t *pids = calloc(pipeline->count, sizeof *pids);
  if (pids == NULL) {
    sh->last_status = 1;
    return;
  }
  // 子を待つ間、シェル自身は Ctrl-C で終わらない（signals.c の表）。
  signals_for_waiting();
  int previous_read = -1;  // 前のコマンドの出力を読む側。最初のコマンドにはない
  size_t started = 0;
  for (size_t i = 0; i < pipeline->count; i++) {
    int pipe_fds[2] = {-1, -1};
    if (i + 1 < pipeline->count && pipe(pipe_fds) != 0) {
      dprintf(2, "minishell: pipe: %s\n", strerror(errno));
      break;
    }
    pid_t pid = fork();
    if (pid < 0) {
      dprintf(2, "minishell: fork: %s\n", strerror(errno));
      if (pipe_fds[0] >= 0) close(pipe_fds[0]);
      if (pipe_fds[1] >= 0) close(pipe_fds[1]);
      break;
    }
    if (pid == 0) {
      // 子: 前の pipe の読む側を fd 0 に、今の pipe の書く側を fd 1 にする。残りの pipe の fd は全部閉じる
      // （閉じ忘れると、読む側が「書く人がまだいる」と思って、ファイルの終わりが来ない。p07）。
      if (previous_read >= 0) {
        dup2(previous_read, STDIN_FILENO);
        close(previous_read);
      }
      if (pipe_fds[1] >= 0) {
        dup2(pipe_fds[1], STDOUT_FILENO);
        close(pipe_fds[1]);
        close(pipe_fds[0]);
      }
      free(pids);
      run_in_child(sh, &pipeline->commands[i]);
    }
    // 親: 子に渡した端を閉じ、次の子のために今の pipe の読む側を取っておく。
    pids[started++] = pid;
    if (previous_read >= 0) close(previous_read);
    if (pipe_fds[1] >= 0) close(pipe_fds[1]);
    previous_read = pipe_fds[0];
  }
  if (previous_read >= 0) close(previous_read);

  // 起動した子を全部待つ。$? は最後のコマンドのもの（途中のコマンドの失敗は $? に出ない。bash と同じ）。
  int status = 1;
  for (size_t i = 0; i < started; i++) {
    int wait_status;
    while (waitpid(pids[i], &wait_status, 0) < 0 && errno == EINTR) {
    }
    if (i == pipeline->count - 1) status = status_from_wait(sh, wait_status);
  }
  free(pids);
  sh->last_status = status;
}
