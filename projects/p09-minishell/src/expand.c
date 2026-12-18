// 読む順番 5/10
//   前に読む: src/parser.c
//   次に読む: src/env.c
//   このファイルが使う: src/env.c の env_get
//   このファイルを使う: src/exec.c（実行の直前に、語とリダイレクトの先を展開する）、src/parser.c（remove_quotes）
//
// 展開: 展開前の語（引用符を含む）を、プログラムに渡す引数にする。3 つのことを、左から 1 回で行う。
//   1. 引用符を外す。'…' の中はそのまま、"…" の中は $ だけ展開する
//   2. $NAME と $? を値に置き換える
//   3. 引用符の外の $ の値に空白があれば、そこで語を分ける（単語分割）
//
//   例: X="a   b" のとき
//     展開前の語     結果の引数
//     $X             "a"、"b"          （引用符の外なので分ける）
//     "$X"           "a   b"           （引用符の中なので分けない）
//     'x$X'          "x$X"             （' の中は展開しない）
//     ""             ""                （空の引数が 1 つ。引用符があれば、空でも引数になる）
//     $UNSET         （なし）           （値が空で引用符もないので、引数が消える）
//
// 【簡略化】チルダ（~）、ワイルドカード（*）、$'…'・$"…" の特別な意味、IFS の変更は扱わない。
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minishell.h"

// 伸びる文字列。
struct text {
  char *data;
  size_t length;
  size_t cap;
};

static int text_add(struct text *t, char c) {
  // t の後ろに 1 文字足す。例: "ab"（cap 2）に 'c' → cap 4 に広げて "abc"
  if (t->length + 1 >= t->cap) {
    size_t new_cap = t->cap == 0 ? 16 : t->cap * 2;
    char *grown = realloc(t->data, new_cap);
    if (grown == NULL) return -1;
    t->data = grown;
    t->cap = new_cap;
  }
  t->data[t->length++] = c;
  t->data[t->length] = '\0';
  return 0;
}

static int text_add_string(struct text *t, const char *s) {
  for (; *s != '\0'; s++)
    if (text_add(t, *s) != 0) return -1;
  return 0;
}

// 展開の結果の引数の並び（NULL で終わる）。
struct fields {
  char **items;
  size_t count;
};

static int fields_push(struct fields *f, struct text *current) {
  // 作りかけの語 current を、引数の並びに移す（current は空になる）。
  //   例: items { "a" }、current "b" → items { "a", "b" }、current は空
  char **grown = realloc(f->items, (f->count + 2) * sizeof *grown);
  if (grown == NULL) return -1;
  f->items = grown;
  f->items[f->count] = current->data != NULL ? current->data : strdup("");
  if (f->items[f->count] == NULL) return -1;
  f->count++;
  f->items[f->count] = NULL;
  current->data = NULL;
  current->length = 0;
  current->cap = 0;
  return 0;
}

static const char *lookup(struct shell *sh, const char *word, size_t *i, char *status_buffer) {
  // word[*i] は '$'。その後の名前を読み、値を返す（なければ ""）。*i は名前の後ろに進める。
  // 名前が続かない '$' は、'$' 自身を返す（bash と同じ。例: "echo $" → "$"）。
  //
  // 例: word = "$HOME/x"、*i = 0 → 名前 "HOME"、*i = 5、"/root" を返す
  //     word = "$?"、last_status 127 → *i = 2、"127"
  size_t at = *i + 1;
  if (word[at] == '?') {
    snprintf(status_buffer, 16, "%d", sh->last_status);
    *i = at + 1;
    return status_buffer;
  }
  // 名前は、英字か '_' で始まり、英数字か '_' が続く（env.c の is_valid_name と同じ規則）。
  size_t length = 0;
  while (is_valid_name(word + at, length + 1)) length++;
  if (length == 0) {
    *i = at;
    return "$";
  }
  *i = at + length;
  // 名前を NUL で終わる箱に写す。255 文字を超える名前は切り詰める【簡略化】。
  char name[256];
  if (length >= sizeof name) length = sizeof name - 1;
  memcpy(name, word + at, length);
  name[length] = '\0';
  const char *value = env_get(sh, name);
  return value != NULL ? value : "";
}

static int expand_one(struct shell *sh, const char *word, int split, struct fields *out) {
  // 1 つの語を展開して、out に 0 個以上の引数を足す。split が 0 なら単語分割しない（リダイレクトの先など）。
  //
  // 例: word = he"$X"'!'、X = "l l"、split 1
  //   位置 | 文字 | 状態        | current        | has_text
  //   0-1  | he   | 引用符の外  | "he"           | 1
  //   2    | "    | " の中へ     |                |
  //   3    | $X   | " の中      | "hel l"（分けない）| 1
  //   6    | "    | 外へ         |                |
  //   7    | '!'  | ' の中をそのまま | "hel l!"   | 1
  //   終わり: has_text なので "hel l!" を 1 つの引数にする
  struct text current = {NULL, 0, 0};
  int has_text = 0;  // 引用符か文字があった（空でも引数にする）
  char status_buffer[16];
  size_t i = 0;
  while (word[i] != '\0') {
    char c = word[i];
    if (c == '\'') {
      // ' の中は、次の ' まで何も解釈しない。
      has_text = 1;
      for (i++; word[i] != '\''; i++)
        if (text_add(&current, word[i]) != 0) goto fail;
      i++;
    } else if (c == '"') {
      // " の中は、$ だけを展開する。値は分けない。
      has_text = 1;
      for (i++; word[i] != '"';) {
        if (word[i] == '$') {
          const char *value = lookup(sh, word, &i, status_buffer);
          if (text_add_string(&current, value) != 0) goto fail;
        } else if (text_add(&current, word[i++]) != 0) {
          goto fail;
        }
      }
      i++;
    } else if (c == '$' && (word[i + 1] == '"' || word[i + 1] == '\'')) {
      // $"…" と $'…'。bash では特別な意味があるが、ここでは $ を捨てて、ただの引用符として読む【簡略化】。
      i++;
    } else if (c == '$') {
      const char *value = lookup(sh, word, &i, status_buffer);
      // 値の中の空白（スペース・タブ・改行）で、語を区切る。
      //   例: current "x"、value " a b" → "x" を引数にして、"a"、続けて "b" を作りかけに
      for (; *value != '\0'; value++) {
        if (split && (*value == ' ' || *value == '\t' || *value == '\n')) {
          if (has_text && fields_push(out, &current) != 0) goto fail;
          has_text = 0;
        } else {
          if (text_add(&current, *value) != 0) goto fail;
          has_text = 1;
        }
      }
    } else {
      if (text_add(&current, c) != 0) goto fail;
      has_text = 1;
      i++;
    }
  }
  if (has_text) return fields_push(out, &current);
  free(current.data);
  return 0;

fail:
  free(current.data);
  return -1;
}

char **expand_words(struct shell *sh, char **words, size_t count) {
  // 語の並びを展開した argv（NULL で終わる）。全部が消えたら { NULL }（呼び出し元はコマンドなしとして扱う）。
  //   例: { "echo", "$X", "\"$X\"" }、X = "a  b" → { "echo", "a", "b", "a  b", NULL }
  struct fields out = {NULL, 0};
  out.items = calloc(1, sizeof *out.items);
  if (out.items == NULL) return NULL;
  for (size_t w = 0; w < count; w++) {
    if (expand_one(sh, words[w], 1, &out) != 0) {
      free_strings(out.items);
      return NULL;
    }
  }
  return out.items;
}

char *expand_redirect_target(struct shell *sh, const char *word) {
  // リダイレクトの先のファイル名。展開してちょうど 1 語にならなければ、bash と同じく
  // "ambiguous redirect" を書いて NULL（例: X="a b" で "> $X"）。
  struct fields out = {NULL, 0};
  if (expand_one(sh, word, 1, &out) != 0 || out.count != 1) {
    if (out.count != 1) dprintf(2, "minishell: %s: ambiguous redirect\n", word);
    free_strings(out.items);
    return NULL;
  }
  char *name = out.items[0];
  free(out.items);
  return name;
}

char *expand_heredoc_line(struct shell *sh, const char *line) {
  // here document の本文の 1 行で、$ だけを展開する（引用符はそのまま文字として残す）。
  //   例: "home=$HOME 'q'" → "home=/root 'q'"
  struct text result = {NULL, 0, 0};
  char status_buffer[16];
  for (size_t i = 0; line[i] != '\0';) {
    if (line[i] == '$') {
      if (text_add_string(&result, lookup(sh, line, &i, status_buffer)) != 0) break;
    } else if (text_add(&result, line[i++]) != 0) {
      break;
    }
  }
  return result.data != NULL ? result.data : strdup("");
}

char *remove_quotes(const char *word) {
  // 引用符を外すだけ（展開しない）。here document の区切りの語に使う。
  //   例: "'E'OF" → "EOF"
  struct text result = {NULL, 0, 0};
  for (size_t i = 0; word[i] != '\0'; i++) {
    if (word[i] == '\'' || word[i] == '"') {
      char quote = word[i];
      for (i++; word[i] != quote; i++)
        if (text_add(&result, word[i]) != 0) return NULL;
    } else if (text_add(&result, word[i]) != 0) {
      return NULL;
    }
  }
  return result.data != NULL ? result.data : strdup("");
}
