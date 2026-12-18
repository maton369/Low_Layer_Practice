// 読む順番 10/10
//   前に読む: src/exec.c
//   次に読む: なし（tests/run_tests.sh と tests/interactive.py で動きを確かめる）
//   このファイルが使う: src/ のすべて
//   このファイルを使う: なし（プログラムの入口）
//
// minishell [スクリプトのファイル]
//   ファイルを渡すと、その行を順に実行する（非対話）。渡さなければ fd 0 から読み、fd 0 が端末なら対話にする
//   （プロンプトを出し、Ctrl-C で行を捨てる）。
//
// 1 行ごとの流れ: 読む（input.c）→ 字句（lexer.c）→ 構文（parser.c）→ 実行（exec.c。展開は実行の直前）
// 非対話で構文エラーが出たら、bash と同じく、残りを実行せずに 2 で終わる。
#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "minishell.h"

char *string_join(const char *left, const char *right) {
  // 2 つをつないだ新しい文字列（malloc）。例: ("PWD=", "/tmp") → "PWD=/tmp"
  size_t left_length = strlen(left);
  size_t right_length = strlen(right);
  char *joined = malloc(left_length + right_length + 1);
  if (joined == NULL) return NULL;
  memcpy(joined, left, left_length);
  memcpy(joined + left_length, right, right_length + 1);
  return joined;
}

void free_strings(char **strings) {
  // NULL で終わる文字列の配列を、中身ごと解放する。NULL を渡してもよい。
  if (strings == NULL) return;
  for (size_t i = 0; strings[i] != NULL; i++) free(strings[i]);
  free(strings);
}

static int run_line(struct shell *sh, const char *line) {
  // 1 行を実行する。構文エラーなら 2 を $? に入れて −1 を返す（非対話なら main が終わる）。
  //
  // 例: line = "echo $USER | wc -c"
  //   lex_line      → [WORD echo] [WORD $USER] [PIPE] [WORD wc] [WORD -c]
  //   parse_pipeline→ commands { {echo, $USER}, {wc, -c} }
  //   execute       → 2 つの子。$? = wc の終了コード
  struct token_list tokens;
  if (lex_line(line, &tokens) != 0) {
    sh->last_status = 2;
    return -1;
  }
  struct pipeline pipeline;
  int parsed = parse_pipeline(&tokens, &sh->in, &pipeline);
  token_list_free(&tokens);
  if (parsed != 0) {
    sh->last_status = 2;
    return -1;
  }
  execute_pipeline(sh, &pipeline);
  pipeline_free(&pipeline);
  return 0;
}

int main(int argc, char **argv, char **envp) {
  struct shell sh;
  memset(&sh, 0, sizeof sh);
  if (env_init(&sh, envp) != 0) {
    dprintf(2, "minishell: out of memory\n");
    return 1;
  }

  // 読み元を決める。例: "minishell s.sh" → s.sh を開いて非対話。引数なしで端末から → fd 0 で対話。
  int fd = STDIN_FILENO;
  if (argc > 1) {
    fd = open(argv[1], O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
      dprintf(2, "minishell: %s: cannot open\n", argv[1]);
      env_free(&sh);
      return 127;
    }
  }
  input_init(&sh.in, fd, argc == 1 && isatty(STDIN_FILENO));

  while (!sh.should_exit) {
    signals_for_prompt();
    char *line = input_read_line(&sh.in, "minishell$ ");
    // 行を読んでいる間に Ctrl-C があった: bash と同じく $? を 130 にする。
    if (signals_take_interrupt()) sh.last_status = 130;
    if (line == NULL) {
      // 入力の終わり（Ctrl-D・ファイルの終わり）: 最後の終了コードで終わる。対話なら bash と同じく "exit" と書く。
      if (sh.in.interactive) dprintf(2, "exit\n");
      sh.exit_status = sh.last_status;
      break;
    }
    int result = run_line(&sh, line);
    free(line);
    if (result != 0 && !sh.in.interactive) {
      sh.exit_status = 2;
      break;
    }
  }
  if (fd != STDIN_FILENO) close(fd);
  env_free(&sh);
  return sh.exit_status;
}
