// 読む順番 3/10
//   前に読む: src/input.c
//   次に読む: src/parser.c
//   このファイルが使う: malloc・free
//   このファイルを使う: src/main.c
//
// 字句解析: 1 行を、語（WORD）と演算子（| < > >> <<）の並びに分ける。
// 引用符は外さず、語の中に残す。引用符の中の | や空白は、語の一部として扱う（ここで区別しておかないと、
// 構文解析の段で "a|b" の | をパイプと取り違える。SUBJECT.md の問い 1）。
// $ の展開も、ここではしない（展開は実行の直前。expand.c）。
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minishell.h"

static int push(struct token_list *list, enum token_kind kind, char *text) {
  // list の後ろに 1 つ足す。足りなければ 2 倍に広げる。失敗で −1（text は解放する）。
  //   例: count 4、cap 4 → cap 8 に広げてから items[4] に入れ、count 5
  if (list->count == list->cap) {
    size_t new_cap = list->cap == 0 ? 8 : list->cap * 2;
    struct token *grown = realloc(list->items, new_cap * sizeof *grown);
    if (grown == NULL) {
      free(text);
      return -1;
    }
    list->items = grown;
    list->cap = new_cap;
  }
  list->items[list->count].kind = kind;
  list->items[list->count].text = text;
  list->count++;
  return 0;
}

static int is_operator_char(char c) {
  return c == '|' || c == '<' || c == '>';
}

static int is_blank(char c) {
  return c == ' ' || c == '\t';
}

void token_list_free(struct token_list *list) {
  for (size_t i = 0; i < list->count; i++) free(list->items[i].text);
  free(list->items);
  list->items = NULL;
  list->count = 0;
  list->cap = 0;
}

int lex_line(const char *line, struct token_list *out) {
  // line を out に分ける。成功で 0。引用符が閉じていなければ、エラーを書いて −1（out は解放済み）。
  //
  // 例: line = echo "a | b">f|wc
  //   位置 | 文字 | する事
  //   0    | e    | 語の始まり。"echo" まで読む（空白で終わる）→ [WORD echo]
  //   5    | "    | 語の始まり。引用符の中は閉じるまで読み飛ばす → "a | b" の後の > で終わる → [WORD "a | b"]
  //   12   | >    | 次が > でないので 1 文字の演算子 → [GREAT]
  //   13   | f    | 語 → [WORD f]（| で終わる）
  //   14   | |    | [PIPE]
  //   15   | w    | [WORD wc]
  out->items = NULL;
  out->count = 0;
  out->cap = 0;
  size_t i = 0;
  while (line[i] != '\0') {
    // 空白は区切りなので捨てる。
    if (is_blank(line[i])) {
      i++;
      continue;
    }
    // 演算子。2 文字のもの（>> <<）を先に見る。
    if (is_operator_char(line[i])) {
      enum token_kind kind;
      if (line[i] == '|') {
        kind = TOKEN_PIPE;
        i += 1;
      } else if (line[i + 1] == line[i]) {
        kind = line[i] == '<' ? TOKEN_DLESS : TOKEN_DGREAT;
        i += 2;
      } else {
        kind = line[i] == '<' ? TOKEN_LESS : TOKEN_GREAT;
        i += 1;
      }
      if (push(out, kind, NULL) != 0) goto fail;
      continue;
    }
    // 語: 引用符の外の空白か演算子まで。引用符の中は、同じ引用符が来るまで何でも語の一部。
    //   例: he"l l"o'|' → 1 つの語（引用符を含めて 11 文字）
    size_t start = i;
    while (line[i] != '\0' && !is_blank(line[i]) && !is_operator_char(line[i])) {
      if (line[i] == '\'' || line[i] == '"') {
        char quote = line[i];
        const char *close = strchr(line + i + 1, quote);
        if (close == NULL) {
          // bash と同じ文言（bash は、続きの行を読みに行ってから、ファイルの終わりでこれを出す）。
          dprintf(2, "minishell: unexpected EOF while looking for matching `%c'\n", quote);
          token_list_free(out);
          return -1;
        }
        i = (size_t)(close - line) + 1;
      } else {
        i++;
      }
    }
    char *text = malloc(i - start + 1);
    if (text == NULL) goto fail;
    memcpy(text, line + start, i - start);
    text[i - start] = '\0';
    if (push(out, TOKEN_WORD, text) != 0) goto fail;
  }
  return 0;

fail:
  dprintf(2, "minishell: out of memory\n");
  token_list_free(out);
  return -1;
}
