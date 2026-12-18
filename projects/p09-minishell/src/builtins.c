// 読む順番 7/10
//   前に読む: src/env.c
//   次に読む: src/signals.c
//   このファイルが使う: src/env.c、chdir・getcwd（POSIX）
//   このファイルを使う: src/exec.c
//
// 組み込みコマンド: シェルのプロセスの中で実行するコマンド。
// cd・export・unset・exit は、シェル自身の状態（今のディレクトリ・環境変数・終わるか）を変えるので、
// 子プロセスで実行しても意味がない（子の今のディレクトリが変わるだけで、子が終わると消える。SUBJECT.md の問い 2）。
// echo・pwd・env は子でもよいが、fork を省けるので組み込みにしてある（bash も同じ）。
//
// どれも、成功で 0、失敗で 1 を返す（exit の引数の誤りは 2）。出力は fd 1 と 2 に直接書く
// （exec.c がリダイレクトで fd 1 を差し替えてから呼ぶので、"echo hi > f" が f に書かれる）。
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "minishell.h"

static int count_args(char **argv) {
  int count = 0;
  while (argv[count] != NULL) count++;
  return count;
}

static int builtin_echo(char **argv) {
  // echo [-n…] 引数…。-n（-nnn も同じ）が続く間は、改行を付けない印として読む。
  //   例: { "echo", "-n", "-nn", "a", "b" } → "a b"（改行なし）
  //       { "echo", "-nx", "a" } → "-nx a\n"（-n の後に n 以外があれば、ふつうの引数）
  int i = 1;
  int newline = 1;
  while (argv[i] != NULL && argv[i][0] == '-' && argv[i][1] == 'n') {
    size_t k = 1;
    while (argv[i][k] == 'n') k++;
    if (argv[i][k] != '\0') break;
    newline = 0;
    i++;
  }
  for (int first = 1; argv[i] != NULL; i++, first = 0) {
    if (!first) dprintf(1, " ");
    dprintf(1, "%s", argv[i]);
  }
  if (newline) dprintf(1, "\n");
  return 0;
}

static int builtin_cd(struct shell *sh, char **argv) {
  // cd [ディレクトリ]。引数がなければ $HOME。成功したら PWD を新しい場所にする。
  //   例: { "cd", "/tmp" } → chdir("/tmp")（カーネルがこのプロセスの今のディレクトリを変える）→ PWD=/tmp
  // 引数が多すぎるときの終了コードは 2【観測（この環境の bash 5.3 で 2。tests/cases/09-cd-pwd.sh）】。
  if (count_args(argv) > 2) {
    dprintf(2, "minishell: cd: too many arguments\n");
    return 2;
  }
  const char *target = argv[1];
  if (target == NULL) {
    target = env_get(sh, "HOME");
    if (target == NULL) {
      dprintf(2, "minishell: cd: HOME not set\n");
      return 1;
    }
  }
  if (chdir(target) != 0) {
    dprintf(2, "minishell: cd: %s: %s\n", target, strerror(errno));
    return 1;
  }
  char cwd[PATH_MAX];
  if (getcwd(cwd, sizeof cwd) != NULL) {
    char *entry = string_join("PWD=", cwd);
    if (entry != NULL) env_set(sh, entry);
    free(entry);
  }
  return 0;
}

static int builtin_pwd(void) {
  char cwd[PATH_MAX];
  if (getcwd(cwd, sizeof cwd) == NULL) {
    dprintf(2, "minishell: pwd: %s\n", strerror(errno));
    return 1;
  }
  dprintf(1, "%s\n", cwd);
  return 0;
}

static int compare_entries(const void *left, const void *right) {
  return strcmp(*(char *const *)left, *(char *const *)right);
}

static int print_exports(struct shell *sh) {
  // 引数なしの export: 全部の変数を名前の順に "declare -x NAME="value"" の形で書く（bash の形）。
  // 【簡略化】bash は値の中の " $ \ ` の前に \ を付けるが、ここでは付けない。
  //   例: { "PATH=/bin", "B" } → declare -x B ／ declare -x PATH="/bin"
  char **sorted = malloc((sh->env_count + 1) * sizeof *sorted);
  if (sorted == NULL) return 1;
  memcpy(sorted, sh->env, (sh->env_count + 1) * sizeof *sorted);
  qsort(sorted, sh->env_count, sizeof *sorted, compare_entries);
  for (size_t i = 0; i < sh->env_count; i++) {
    const char *equals = strchr(sorted[i], '=');
    if (equals == NULL)
      dprintf(1, "declare -x %s\n", sorted[i]);
    else
      dprintf(1, "declare -x %.*s=\"%s\"\n", (int)(equals - sorted[i]), sorted[i], equals + 1);
  }
  free(sorted);
  return 0;
}

static int builtin_export(struct shell *sh, char **argv) {
  // export NAME=value… / export NAME…。名前が正しくない引数は、エラーを書いて飛ばし、最後に 1 を返す。
  //   例: { "export", "A=1", "=x", "B" } → A=1 を入れる、"=x" はエラー、B を値なしで入れる → 1
  if (argv[1] == NULL) return print_exports(sh);
  int status = 0;
  for (int i = 1; argv[i] != NULL; i++) {
    const char *equals = strchr(argv[i], '=');
    size_t length = equals != NULL ? (size_t)(equals - argv[i]) : strlen(argv[i]);
    if (!is_valid_name(argv[i], length)) {
      dprintf(2, "minishell: export: `%s': not a valid identifier\n", argv[i]);
      status = 1;
      continue;
    }
    if (env_set(sh, argv[i]) != 0) status = 1;
  }
  return status;
}

static int builtin_unset(struct shell *sh, char **argv) {
  int status = 0;
  for (int i = 1; argv[i] != NULL; i++) {
    if (!is_valid_name(argv[i], strlen(argv[i]))) {
      dprintf(2, "minishell: unset: `%s': not a valid identifier\n", argv[i]);
      status = 1;
      continue;
    }
    env_unset(sh, argv[i]);
  }
  return status;
}

static int builtin_env(struct shell *sh, char **argv) {
  // 値のある変数だけを書く（値のない export は書かない。bash から呼ぶ /usr/bin/env と同じ見え方）。
  // 【簡略化】引数（env NAME=value command）は扱わない。
  if (argv[1] != NULL) {
    dprintf(2, "minishell: env: arguments are not supported\n");
    return 1;
  }
  for (size_t i = 0; i < sh->env_count; i++)
    if (strchr(sh->env[i], '=') != NULL) dprintf(1, "%s\n", sh->env[i]);
  return 0;
}

static int parse_exit_code(const char *text, long *out) {
  // exit の引数を読む。前後の空白・符号・数字だけで、long に収まれば 0。
  //   例: "42" → 42、"-1" → −1、"300" → 300、"abc" → −1（誤り）、"99999999999999999999" → 誤り（あふれる）
  char *end;
  errno = 0;
  long value = strtol(text, &end, 10);
  while (*end == ' ' || *end == '\t') end++;
  if (errno != 0 || end == text || *end != '\0') return -1;
  *out = value;
  return 0;
}

static int builtin_exit(struct shell *sh, char **argv) {
  // exit [n]。シェルを n & 255 で終わる印を付ける（実際に終わるのは main.c のループ。片付けをしてから）。
  //   例: exit 300 → 300 & 255 = 44（bash も 44）
  //       exit abc → エラー、終わらずに 2 を返す
  //       exit 1 2 → エラー、終わらずに 2 を返す
  // 引数の誤りで終わらないのは、この環境の bash 5.3.9 の動き【観測（スクリプト・bash -c・対話のどれでも、
  // "numeric argument required" を書いて次の行に進んだ。古い bash は 2 で終わっていたと記憶している【推測】）】。
  if (sh->in.interactive) dprintf(2, "exit\n");
  if (argv[1] == NULL) {
    sh->should_exit = 1;
    sh->exit_status = sh->last_status;
    return sh->last_status;
  }
  long value;
  if (parse_exit_code(argv[1], &value) != 0) {
    dprintf(2, "minishell: exit: %s: numeric argument required\n", argv[1]);
    return 2;
  }
  if (argv[2] != NULL) {
    dprintf(2, "minishell: exit: too many arguments\n");
    return 2;
  }
  sh->should_exit = 1;
  sh->exit_status = (int)(value & 255);
  return sh->exit_status;
}

int is_builtin(const char *name) {
  static const char *const names[] = {"echo", "cd", "pwd", "export", "unset", "env", "exit", NULL};
  for (int i = 0; names[i] != NULL; i++)
    if (strcmp(name, names[i]) == 0) return 1;
  return 0;
}

int run_builtin(struct shell *sh, char **argv) {
  if (strcmp(argv[0], "echo") == 0) return builtin_echo(argv);
  if (strcmp(argv[0], "cd") == 0) return builtin_cd(sh, argv);
  if (strcmp(argv[0], "pwd") == 0) return builtin_pwd();
  if (strcmp(argv[0], "export") == 0) return builtin_export(sh, argv);
  if (strcmp(argv[0], "unset") == 0) return builtin_unset(sh, argv);
  if (strcmp(argv[0], "env") == 0) return builtin_env(sh, argv);
  return builtin_exit(sh, argv);
}
