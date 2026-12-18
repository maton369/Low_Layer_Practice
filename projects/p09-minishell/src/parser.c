// 読む順番 4/10
//   前に読む: src/lexer.c
//   次に読む: src/expand.c
//   このファイルが使う: src/input.c（here document の本文を読む）、src/expand.c の remove_quotes
//   このファイルを使う: src/main.c
//
// 構文解析: 字句の並びを、| で区切ったコマンドの並び（パイプライン）にする。
// 文法（この課題の範囲。&&・||・( )・; は扱わない【簡略化】）:
//
//   pipeline := command ( '|' command )*
//   command  := ( WORD | redirect )+
//   redirect := ( '<' | '>' | '>>' | '<<' ) WORD
//
// here document の本文は、構文解析の時点で読む（bash も、コマンドを実行する前に本文を全部読む）。
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minishell.h"

static const char *token_name(const struct token_list *tokens, size_t index) {
  // エラーの文言に出す字句の名前。行の終わりなら "newline"（bash と同じ）。
  if (index >= tokens->count) return "newline";
  switch (tokens->items[index].kind) {
    case TOKEN_PIPE: return "|";
    case TOKEN_LESS: return "<";
    case TOKEN_GREAT: return ">";
    case TOKEN_DGREAT: return ">>";
    case TOKEN_DLESS: return "<<";
    default: return tokens->items[index].text;
  }
}

static int syntax_error(const struct token_list *tokens, size_t index) {
  dprintf(2, "minishell: syntax error near unexpected token `%s'\n", token_name(tokens, index));
  return -1;
}

static char *read_heredoc(struct input *in, const char *delimiter) {
  // 区切りの行（delimiter とちょうど同じ行）が来るまで、行を読んで "行\n" をつないだ本文を返す。
  //
  // 例: 区切り "EOF"、続きの行が "a"・"$HOME"・"EOF"
  //   回 | 読んだ行 | body
  //   1  | "a"      | "a\n"
  //   2  | "$HOME"  | "a\n$HOME\n"（展開は実行のとき。expand_heredoc_line）
  //   3  | "EOF"    | 区切りなので終わる
  char *body = calloc(1, 1);
  size_t length = 0;
  while (body != NULL) {
    char *line = input_read_line(in, "> ");
    if (line == NULL) {
      // bash は警告を書き、そこまでを本文にする。
      dprintf(2, "minishell: warning: here-document delimited by end-of-file (wanted `%s')\n", delimiter);
      break;
    }
    if (strcmp(line, delimiter) == 0) {
      free(line);
      break;
    }
    size_t line_length = strlen(line);
    char *grown = realloc(body, length + line_length + 2);
    if (grown == NULL) {
      free(line);
      free(body);
      return NULL;
    }
    body = grown;
    memcpy(body + length, line, line_length);
    length += line_length;
    body[length++] = '\n';
    body[length] = '\0';
    free(line);
  }
  return body;
}

static int add_word(struct command *cmd, const char *text) {
  // cmd->words の後ろに text の写しを足し、NULL で終わらせる。
  //   例: words { "echo", NULL }（count 1）に "hi" → { "echo", "hi", NULL }（count 2）
  char **grown = realloc(cmd->words, (cmd->word_count + 2) * sizeof *grown);
  if (grown == NULL) return -1;
  cmd->words = grown;
  cmd->words[cmd->word_count] = strdup(text);
  if (cmd->words[cmd->word_count] == NULL) return -1;
  cmd->word_count++;
  cmd->words[cmd->word_count] = NULL;
  return 0;
}

static int add_redir(struct command *cmd, enum token_kind kind, const char *target, struct input *in) {
  // cmd->redirs の後ろに 1 つ足す。here document なら、ここで本文を読む。
  //   例: kind TOKEN_DLESS、target "'EOF'" → 区切り "EOF"（引用符を外す）、heredoc_expand 0（引用符があったので展開しない）
  struct redir *grown = realloc(cmd->redirs, (cmd->redir_count + 1) * sizeof *grown);
  if (grown == NULL) return -1;
  cmd->redirs = grown;
  struct redir *r = &cmd->redirs[cmd->redir_count];
  r->heredoc_body = NULL;
  r->heredoc_expand = 0;
  if (kind == TOKEN_DLESS) {
    r->kind = REDIR_HEREDOC;
    r->target = remove_quotes(target);
    // 区切りの語に引用符が 1 つでもあれば、本文の $ を展開しない【仕様（bash(1) の Here Documents）】。
    r->heredoc_expand = strchr(target, '\'') == NULL && strchr(target, '"') == NULL;
    if (r->target != NULL) r->heredoc_body = read_heredoc(in, r->target);
    if (r->target == NULL || r->heredoc_body == NULL) {
      free(r->target);
      free(r->heredoc_body);
      return -1;
    }
  } else {
    r->kind = kind == TOKEN_LESS ? REDIR_IN : kind == TOKEN_GREAT ? REDIR_OUT : REDIR_APPEND;
    r->target = strdup(target);
    if (r->target == NULL) return -1;
  }
  cmd->redir_count++;
  return 0;
}

int parse_pipeline(const struct token_list *tokens, struct input *in, struct pipeline *out) {
  // tokens を out にする。成功で 0（字句がなければ count 0 の空のパイプライン）。構文エラーで −1（out は解放済み）。
  //
  // 例: [WORD cat] [DLESS] [WORD E] [PIPE] [WORD wc] [WORD -l]
  //   i | 字句     | する事
  //   0 | cat      | commands[0] の words に "cat"
  //   1 | <<       | 次が WORD なので、commands[0] の redirs に here document（区切り "E"、本文を読む）。i を 2 進める
  //   3 | |        | 前にコマンドがあり、後ろも WORD → commands[1] を始める
  //   4 | wc       | commands[1] の words に "wc"
  //   5 | -l       | commands[1] の words に "-l"
  out->commands = NULL;
  out->count = 0;
  if (tokens->count == 0) return 0;

  size_t i = 0;
  for (;;) {
    // 新しいコマンドを始める。
    struct command *grown = realloc(out->commands, (out->count + 1) * sizeof *grown);
    if (grown == NULL) goto fail;
    out->commands = grown;
    struct command *cmd = &out->commands[out->count++];
    cmd->words = NULL;
    cmd->word_count = 0;
    cmd->redirs = NULL;
    cmd->redir_count = 0;

    // コマンドの中身: | か行の終わりまで。
    while (i < tokens->count && tokens->items[i].kind != TOKEN_PIPE) {
      const struct token *t = &tokens->items[i];
      if (t->kind == TOKEN_WORD) {
        if (add_word(cmd, t->text) != 0) goto fail;
        i++;
        continue;
      }
      // リダイレクトの後には、必ず語が来る。例: "echo >" → 行の終わり → near `newline'
      if (i + 1 >= tokens->count || tokens->items[i + 1].kind != TOKEN_WORD) {
        syntax_error(tokens, i + 1);
        pipeline_free(out);
        return -1;
      }
      if (add_redir(cmd, t->kind, tokens->items[i + 1].text, in) != 0) goto fail;
      i += 2;
    }
    // 空のコマンド（"| wc" の前、"a || b" の間）は誤り。例: "| echo" → near `|'
    if (cmd->word_count == 0 && cmd->redir_count == 0) {
      syntax_error(tokens, i);
      pipeline_free(out);
      return -1;
    }
    if (i >= tokens->count) return 0;
    // ここは | の上。その後に何もなければ誤り（bash は次の行を読みに行くが、この課題では行ごとに区切る【簡略化】）。
    i++;
    if (i >= tokens->count) {
      syntax_error(tokens, i);
      pipeline_free(out);
      return -1;
    }
  }

fail:
  dprintf(2, "minishell: out of memory\n");
  pipeline_free(out);
  return -1;
}

void pipeline_free(struct pipeline *pipeline) {
  for (size_t c = 0; c < pipeline->count; c++) {
    struct command *cmd = &pipeline->commands[c];
    for (size_t w = 0; w < cmd->word_count; w++) free(cmd->words[w]);
    free(cmd->words);
    for (size_t r = 0; r < cmd->redir_count; r++) {
      free(cmd->redirs[r].target);
      free(cmd->redirs[r].heredoc_body);
    }
    free(cmd->redirs);
  }
  free(pipeline->commands);
  pipeline->commands = NULL;
  pipeline->count = 0;
}
