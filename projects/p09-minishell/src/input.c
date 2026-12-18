// 読む順番 2/10
//   前に読む: src/minishell.h
//   次に読む: src/lexer.c
//   このファイルが使う: read・write（POSIX）、malloc
//   このファイルを使う: src/main.c（コマンドの行）、src/parser.c（here document の本文の行）
//
// 1 行ずつ読む。p03 の get_next_line と同じく、read で読んだ塊を buffer にため、改行までを返す。
// get_next_line を使わずに書き直したのは、2 つの違いが要るため:
//   1. 対話のときに Ctrl-C が来ると、read が EINTR で失敗する。それを「終わり」ではなく「その行を捨てて、
//      プロンプトを出し直す」として扱う（signals.c のハンドラは SA_RESTART を付けない）
//   2. here document の本文も、同じ読み元から続きの行として読む（parser.c）
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "minishell.h"

void input_init(struct input *in, int fd, int interactive) {
  in->fd = fd;
  in->interactive = interactive;
  in->start = 0;
  in->end = 0;
  in->at_eof = 0;
}

static char *append(char *line, size_t *length, const char *bytes, size_t count) {
  // line（長さ *length）の後ろに bytes を count バイト足した、新しい文字列を返す。古い line は解放する。
  //   例: line "ech"（3）、bytes "o hi"（4）→ "echo hi"（7）
  char *grown = malloc(*length + count + 1);
  if (grown == NULL) {
    free(line);
    return NULL;
  }
  if (*length > 0) memcpy(grown, line, *length);
  memcpy(grown + *length, bytes, count);
  *length += count;
  grown[*length] = '\0';
  free(line);
  return grown;
}

char *input_read_line(struct input *in, const char *prompt) {
  // 改行を除いた 1 行を返す（malloc。呼び出し元が free）。入力の終わり（ファイルの終わり、端末の Ctrl-D）で
  // 何も読めていなければ NULL。最後の行に改行がなければ、そこまでを 1 行として返す。
  //
  // 例: ファイルの中身 "echo a\necho b\n"、buffer は空
  //   回 | buffer[start..end)         | する事
  //   1  | （空）                      | read で 14 バイト読む → start 0、end 14
  //   2  | "echo a\necho b\n"          | 改行は 6 バイト目 → "echo a" を返す。start = 7
  //   次の呼び出し: "echo b\n" から "echo b" を返す。start = 14 = end
  //   その次: read が 0（終わり）→ NULL
  if (in->interactive && prompt != NULL && write(STDERR_FILENO, prompt, strlen(prompt)) < 0) {
    // プロンプトが書けなくても、読むことは続ける
  }
  char *line = NULL;
  size_t length = 0;
  for (;;) {
    // 1. buffer にたまっている分から、改行を探す。
    char *newline = memchr(in->buffer + in->start, '\n', in->end - in->start);
    if (newline != NULL) {
      size_t count = (size_t)(newline - (in->buffer + in->start));
      line = append(line, &length, in->buffer + in->start, count);
      in->start += count + 1;  // 改行も読み終えたことにする
      return line;
    }
    // 2. 改行がなければ、たまっている分を line に移して、buffer を空にする。
    if (in->end > in->start) {
      line = append(line, &length, in->buffer + in->start, in->end - in->start);
      if (line == NULL) return NULL;
    }
    in->start = 0;
    in->end = 0;
    if (in->at_eof) break;

    // 3. 続きを読む。read はカーネルに処理が移り、データが来るまで（端末なら Enter まで）眠る。
    ssize_t got = read(in->fd, in->buffer, sizeof in->buffer);
    if (got < 0 && errno == EINTR) {
      // Ctrl-C（SIGINT）で起こされた。打ちかけの行を捨てて、改行とプロンプトを出し直す（bash と同じ見た目）。
      // $? を 130 にするのは main.c（signals_take_interrupt で知る）。
      free(line);
      line = NULL;
      length = 0;
      if (in->interactive && write(STDERR_FILENO, "\n", 1) >= 0 && prompt != NULL &&
          write(STDERR_FILENO, prompt, strlen(prompt)) < 0) {
        // 書けなくても続ける
      }
      continue;
    }
    if (got <= 0) {
      in->at_eof = 1;
      continue;
    }
    in->end = (size_t)got;
  }
  // 入力の終わり: 改行なしで終わった最後の行があれば返す。何もなければ NULL。
  return line;
}
