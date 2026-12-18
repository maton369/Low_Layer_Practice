// 読む順番 2/5（全体の順番と依存は docs/pipex_basics.md の「読む順番」）
//   前に読む: src/pipex.h
//   次に読む: src/child.c
//   このファイルが使う: p01-libft の ft_strncmp・ft_strchr・ft_strjoin・ft_strdup・ft_substr・ft_strlen
//   このファイルを使う: src/child.c（find_command）
//
// コマンドの名前から、実行するファイルのパスを決める（シェルがしていること）。
//
//   名前に '/' がある   → そのパスをそのまま使う（"./noexec.sh"、"/bin/cat"）
//   名前に '/' がない   → 環境変数 PATH の各ディレクトリの中を、前から順に探す（"grep" → "/usr/bin/grep"）
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>

#include "libft.h"
#include "pipex.h"

static const char *path_value(char **envp) {
  // envp（"名前=値" の文字列の配列、最後は NULL）から PATH の値を探す。なければ NULL。
  //   envp = {"HOME=/home/learner", "PATH=/usr/local/bin:/usr/bin:/bin", NULL}
  //   → "/usr/local/bin:/usr/bin:/bin"（"PATH=" の 5 文字の後ろ）
  for (int i = 0; envp != NULL && envp[i] != NULL; i++)
    if (ft_strncmp(envp[i], "PATH=", 5) == 0) return envp[i] + 5;
  return NULL;
}

static char *check_candidate(char *candidate, int *status) {
  // candidate のファイルが実行できればそれを返す。できなければ free して NULL。*status を 127 か 126 にする。
  // access(パス, X_OK) は「このプロセスの権限で実行できるか」をカーネルに尋ねるシステムコール。
  //   "/usr/bin/grep" → 0（実行できる）→ そのまま返す
  //   "./noexec.sh"（権限 644）→ −1、errno = EACCES → 126
  //   "/usr/local/bin/grep"（ない）→ −1、errno = ENOENT → 127
  if (candidate != NULL && access(candidate, X_OK) == 0) return candidate;
  if (candidate != NULL && errno == EACCES) *status = 126;
  free(candidate);
  return NULL;
}

char *find_command(const char *name, char **envp, int *status) {
  // 以下の行ごとの例: name = "grep"、PATH = "/usr/local/bin:/usr/bin:/bin"

  // 見つからないときの既定は 127（コマンドがない）。途中で「あるが実行できない」ものを見つけたら 126 にする（bash と同じ）。
  *status = 127;

  // 空の名前（"" や空白だけの引数）はコマンドにならない。
  if (name == NULL || name[0] == '\0') return NULL;

  // '/' を含むなら、PATH を使わずにそのパスを確かめる。"./noexec.sh" → 126
  if (ft_strchr(name, '/') != NULL) return check_candidate(ft_strdup(name), status);

  // PATH がなければ探す場所がない（bash はこの場合も既定の場所を探すが、この課題では扱わない）。
  const char *path = path_value(envp);
  if (path == NULL) return NULL;

  // ':' で区切った各ディレクトリを、前から順に試す。
  //   "/usr/local/bin" + "/" + "grep" → ない（127 のまま）
  //   "/usr/bin" + "/" + "grep"       → 実行できる → 返す
  // 空の要素（"::" や先頭・末尾の ':'）は、カレントディレクトリを意味する（POSIX の規定）。
  // ft_split は空の要素を落とすので使わず、自分で区切る。
  while (1) {
    const char *colon = ft_strchr(path, ':');
    size_t len = colon != NULL ? (size_t)(colon - path) : ft_strlen(path);
    char *dir = len > 0 ? ft_substr(path, 0, len) : ft_strdup(".");
    char *with_slash = dir != NULL ? ft_strjoin(dir, "/") : NULL;
    char *candidate = with_slash != NULL ? ft_strjoin(with_slash, name) : NULL;
    free(dir);
    free(with_slash);

    // 見つかれば、そのパスを返す（呼び出し側が free する）。
    char *found = check_candidate(candidate, status);
    if (found != NULL) return found;

    // 最後の要素まで試したら終わり。
    if (colon == NULL) return NULL;
    path = colon + 1;
  }
}
