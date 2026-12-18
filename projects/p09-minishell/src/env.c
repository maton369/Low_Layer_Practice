// 読む順番 6/10
//   前に読む: src/expand.c
//   次に読む: src/builtins.c
//   このファイルが使う: malloc・free・strdup
//   このファイルを使う: src/expand.c（$NAME）、src/builtins.c（export・unset・env・cd）、src/exec.c（execve に渡す）
//
// シェルの環境変数を、"NAME=value" の文字列の配列（NULL で終わる）で持つ。execve の 3 つ目の引数と同じ形なので、
// そのまま子に渡せる（02-1 の execve）。値のない export（"export B"）は "B" とだけ持ち、子には渡さない。
//
//   sh->env（例）
//   [0] → "PATH=/usr/bin:/bin"
//   [1] → "HOME=/root"
//   [2] → "B"              （export B。値なし）
//   [3] → NULL
#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <string.h>

#include "minishell.h"

int is_valid_name(const char *text, size_t length) {
  // text の先頭 length 文字が、変数の名前として正しいか。英字か '_' で始まり、英数字か '_' が続く。
  //   例: ("HOME", 4) → 1、("1A", 2) → 0、("A-B", 3) → 0
  if (length == 0) return 0;
  for (size_t i = 0; i < length; i++) {
    char c = text[i];
    int letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
    int digit = c >= '0' && c <= '9';
    if (!letter && !(i > 0 && digit)) return 0;
  }
  return 1;
}

static size_t name_length(const char *entry) {
  // "NAME=value" の NAME の長さ。'=' がなければ全体。例: "HOME=/root" → 4、"B" → 1
  const char *equals = strchr(entry, '=');
  return equals != NULL ? (size_t)(equals - entry) : strlen(entry);
}

static long find(const struct shell *sh, const char *name, size_t length) {
  // 名前が name（length 文字）の項目の添字。なければ −1。
  //   例: name "HOME"（4）→ [1] は "HOME=" で始まり、名前の長さも 4 → 1
  for (size_t i = 0; i < sh->env_count; i++)
    if (name_length(sh->env[i]) == length && strncmp(sh->env[i], name, length) == 0) return (long)i;
  return -1;
}

int env_init(struct shell *sh, char **envp) {
  // 起動時の環境（main の envp）を写す。成功で 0。
  sh->env = calloc(1, sizeof *sh->env);
  sh->env_count = 0;
  if (sh->env == NULL) return -1;
  for (size_t i = 0; envp[i] != NULL; i++)
    if (env_set(sh, envp[i]) != 0) return -1;
  return 0;
}

const char *env_get(const struct shell *sh, const char *name) {
  // 値（'=' の後ろ）を返す。ないか、値のない export なら NULL。
  //   例: "HOME" → "/root"、"B" → NULL
  long at = find(sh, name, strlen(name));
  if (at < 0) return NULL;
  const char *equals = strchr(sh->env[at], '=');
  return equals != NULL ? equals + 1 : NULL;
}

int env_set(struct shell *sh, const char *entry) {
  // entry（"NAME=value" か "NAME"）を入れる。同じ名前があれば置き換える。ただし、値のない "NAME" で、
  // 値のある項目は消さない（bash で "A=1; export A" としても、A の値は残る）。成功で 0。
  //
  // 例: env { "PATH=…", "HOME=/root", NULL }、entry "HOME=/tmp"
  //   [1] "HOME=/root" を解放し、"HOME=/tmp" の写しを入れる
  // 例: entry "X=1"（ない名前）→ 配列を 1 つ伸ばし、[2] = "X=1"、[3] = NULL
  size_t length = name_length(entry);
  long at = find(sh, entry, length);
  if (at >= 0 && strchr(entry, '=') == NULL) return 0;
  char *copy = strdup(entry);
  if (copy == NULL) return -1;
  if (at >= 0) {
    free(sh->env[at]);
    sh->env[at] = copy;
    return 0;
  }
  char **grown = realloc(sh->env, (sh->env_count + 2) * sizeof *grown);
  if (grown == NULL) {
    free(copy);
    return -1;
  }
  sh->env = grown;
  sh->env[sh->env_count++] = copy;
  sh->env[sh->env_count] = NULL;
  return 0;
}

void env_unset(struct shell *sh, const char *name) {
  // name の項目を消し、後ろを 1 つずつ前に詰める。なければ何もしない。
  //   例: { "PATH=…", "X=1", "HOME=…", NULL } から "X" → { "PATH=…", "HOME=…", NULL }
  long at = find(sh, name, strlen(name));
  if (at < 0) return;
  free(sh->env[at]);
  for (size_t i = (size_t)at; i < sh->env_count; i++) sh->env[i] = sh->env[i + 1];
  sh->env_count--;
}

void env_free(struct shell *sh) {
  free_strings(sh->env);
  sh->env = NULL;
  sh->env_count = 0;
}
