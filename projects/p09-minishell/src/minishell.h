// 読む順番 1/10（全体の順番と前提は docs/minishell_basics.md の「読む順番」）
//   前に読む: docs/minishell_basics.md
//   次に読む: src/input.c
//   このファイルが使う: なし
//   このファイルを使う: src/ のすべての .c
//
// シェルの 1 行の処理は、4 つの段に分かれる。段の間で渡す型を、このファイルに集める。
//
//   "echo "$HOME" > out | wc"            input.c   1 行を読む
//        │
//        ▼  lexer.c   字句解析: 空白と演算子で区切る。引用符は外さない（まだ意味を決めない）
//   [WORD echo] [WORD "$HOME"] [GREAT] [WORD out] [PIPE] [WORD wc]
//        │
//        ▼  parser.c  構文解析: | でコマンドに分け、リダイレクトと引数に分ける
//   command[0]: words { echo, "$HOME" }、redirs { > out }
//   command[1]: words { wc }
//        │
//        ▼  expand.c（exec.c が呼ぶ）  展開: $ を値に置き換え、引用符を外し、引用符の外の空白で分ける
//   command[0]: argv { "echo", "/root" }
//        │
//        ▼  exec.c    実行: pipe・fork・リダイレクト・execve・wait
#ifndef MINISHELL_H
#define MINISHELL_H

#include <stddef.h>

// ===== 字句（lexer.c が作る） =====

enum token_kind {
  TOKEN_WORD,    // 演算子でないもの。text に引用符を含めたまま入る（例: "\"$HOME\""）
  TOKEN_PIPE,    // |
  TOKEN_LESS,    // <
  TOKEN_GREAT,   // >
  TOKEN_DGREAT,  // >>
  TOKEN_DLESS,   // <<（here document）
};

struct token {
  enum token_kind kind;
  char *text;  // TOKEN_WORD のときだけ（malloc した文字列）。演算子は NULL
};

// 伸びる配列。count 個が使われていて、cap 個ぶん確保してある。
struct token_list {
  struct token *items;
  size_t count;
  size_t cap;
};

// ===== 構文（parser.c が作る） =====

enum redir_kind { REDIR_IN, REDIR_OUT, REDIR_APPEND, REDIR_HEREDOC };

// 1 つのリダイレクト。
//   REDIR_IN・OUT・APPEND: target = 展開前の語（例: "$F"）
//   REDIR_HEREDOC: target = 区切りの語（引用符を外したもの）、heredoc_body = 読み込んだ本文、
//                  heredoc_expand = 区切りに引用符がなければ 1（本文の $ を展開する）
struct redir {
  enum redir_kind kind;
  char *target;
  char *heredoc_body;
  int heredoc_expand;
};

// パイプでつながれた 1 つのコマンド。words は展開前の語の並び（引用符を含む）。
struct command {
  char **words;  // NULL で終わる
  size_t word_count;
  struct redir *redirs;
  size_t redir_count;
};

// 1 行全体: コマンドを | でつないだもの（パイプライン）。
struct pipeline {
  struct command *commands;
  size_t count;
};

// ===== シェルの状態 =====

// 1 行を読む元。対話（端末）なら prompt を出す。ファイルからなら、まとめて読んでためておく。
struct input {
  int fd;
  int interactive;
  char buffer[4096];
  size_t start;  // buffer の中の、まだ返していない部分の先頭
  size_t end;    // buffer の中の、読み込んだ部分の終わり
  int at_eof;
};

// シェル全体で 1 つ。main.c が作り、各段が読み書きする。
//   env          環境変数（"NAME=value" か、値のない export の "NAME"）の配列。NULL で終わる。malloc したもの
//   last_status  直前のコマンドの終了コード（$? の値）
//   should_exit  exit で 1。main のループが見て終わる
//   exit_status  終わるときの終了コード
struct shell {
  char **env;
  size_t env_count;
  int last_status;
  int should_exit;
  int exit_status;
  struct input in;
};

// ===== 各段の関数 =====

// input.c
void input_init(struct input *in, int fd, int interactive);
char *input_read_line(struct input *in, const char *prompt);  // 改行を除いた 1 行（malloc）。終わりなら NULL

// lexer.c: 成功で 0、閉じていない引用符で −1（エラーを書く）
int lex_line(const char *line, struct token_list *out);
void token_list_free(struct token_list *list);

// parser.c: 成功で 0、構文エラーで −1（エラーを書く）。here document の本文は in から読む
int parse_pipeline(const struct token_list *tokens, struct input *in, struct pipeline *out);
void pipeline_free(struct pipeline *pipeline);

// expand.c
char **expand_words(struct shell *sh, char **words, size_t count);  // 展開した argv（NULL で終わる）
char *expand_redirect_target(struct shell *sh, const char *word);  // 1 語にならなければ NULL
char *expand_heredoc_line(struct shell *sh, const char *line);
char *remove_quotes(const char *word);

// env.c
int env_init(struct shell *sh, char **envp);
const char *env_get(const struct shell *sh, const char *name);
int env_set(struct shell *sh, const char *entry);  // entry は "NAME=value" か "NAME"
void env_unset(struct shell *sh, const char *name);
void env_free(struct shell *sh);
int is_valid_name(const char *text, size_t length);

// builtins.c
int is_builtin(const char *name);
int run_builtin(struct shell *sh, char **argv);

// exec.c
void execute_pipeline(struct shell *sh, struct pipeline *pipeline);

// signals.c
void signals_for_prompt(void);
void signals_for_waiting(void);
void signals_for_child(void);
int signals_take_interrupt(void);

// main.c と exec.c が使う、文字列の小さな道具（free は呼び出し元）
char *string_join(const char *left, const char *right);
void free_strings(char **strings);

#endif
