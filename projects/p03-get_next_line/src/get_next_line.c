// 読む順番 3/3（全体の順番と依存は docs/read_basics.md の「読む順番」）
//   前に読む: src/fd_state.c
//   次に読む: なし（p03 はここで終わり。次の課題は p04-hexdump）
//   このファイルが使う: src/fd_state.c（state_get・state_remove・state_reserve）、p01-libft の ft_memchr・ft_memcpy
//   このファイルを使う: なし（公開する関数。契約は include/get_next_line.h）
//
// fd から 1 行ずつ読む。read(2) は行ではなく「頼んだ数までのバイト」を返すので、
// 改行が見つかるまで読み足し、改行の後ろに読みすぎた分は、次の呼び出しまで持ち越す。
//
//   例: "ab\ncde" を BUFFER_SIZE = 4 で読む
//
//   1 回目の呼び出し   read → "ab\nc"   "ab\n" を返す。"c" を持ち越す
//   2 回目の呼び出し   持ち越し "c" に改行なし → read → "de"（残り 2 バイト）→ 改行なし → read → 0（EOF）
//                      "cde" を返し、状態を消す
//   3 回目の呼び出し   新しい状態で read → 0（EOF）、持ち越しもない → NULL を返し、状態を消す
#include <stdlib.h>
#include <unistd.h>

#include "get_next_line.h"
#include "gnl_int.h"
#include "libft.h"

static char *take_line(t_fdbuf *state, size_t line_len) {
  // 持ち越しの先頭から line_len バイトを、malloc した新しい文字列にして返す。start を line_len だけ進める。
  //
  // 以下の行ごとの例: data = "ab\nc"、start 0、line_len 3

  // 3 文字 + 00 の 4 バイトを確保する。
  char *line = malloc(line_len + 1);
  if (line == NULL) return NULL;

  // data[start] から 3 バイトを写し、最後に 00。
  //   line  | 'a' | 'b' | '\n'|  00 |
  ft_memcpy(line, state->data + state->start, line_len);
  line[line_len] = '\0';

  // 返した分だけ start を進める。data の中身は消さない（次に詰めるときに上書きされる）。
  //   data  | 'a' | 'b' | '\n'| 'c' |    start 0 → 3
  state->start += line_len;
  return line;
}

char *get_next_line(int fd) {
  // fd ごとの状態のリスト。関数の中の static 変数なので、呼び出しが終わっても消えず、次の呼び出しで同じ箱を使う
  // （プログラムのデータ領域に置かれる。docs/read_basics.md の 3 節）。最初は NULL（空のリスト）。
  static t_fdbuf *states = NULL;

  // 以下の行ごとの例: "ab\ncde" を BUFFER_SIZE = 4 で読む、2 回目の呼び出し（持ち越し "c"）

  // 負の fd と、BUFFER_SIZE が 1 未満なら読めない。
  if (fd < 0 || BUFFER_SIZE < 1) return NULL;

  // fd の状態を探す（なければ作る）。2 回目なので、1 回目の状態が見つかる。
  //   state  data = "ab\nc"、start 3、len 4、cap 64
  t_fdbuf *state = state_get(&states, fd);
  if (state == NULL) return NULL;

  // 持ち越しのうち、改行がないと確かめ終えたバイト数（start から数える）。
  // 読み足すたびに、新しく入った部分だけを探せば済むようにする（同じ部分を何度も探さない）。
  size_t checked = 0;

  // 改行が見つかるか、EOF かエラーになるまで繰り返す。
  //   1 周目: 持ち越し "c" に改行なし → read で "de"（2 バイト）
  //   2 周目: 新しい "de" に改行なし → read で 0（EOF）→ "cde" を返す
  for (;;) {
    // まだ確かめていない部分（start + checked から len まで）に改行があるか探す。
    //   1 周目: data[3]〜data[3] の "c" → なし → checked = 1
    //   2 周目: data[4]〜data[5] の "de" → なし → checked = 3
    size_t unchecked = state->len - state->start - checked;
    if (unchecked > 0) {
      char *newline = ft_memchr(state->data + state->start + checked, '\n', unchecked);

      // 改行があれば、持ち越しの先頭から改行までを 1 行として返す（改行を含む）。
      // 例（1 回目の呼び出し）: data = "ab\nc"、改行は data[2] → 2 − 0 + 1 = 3 バイト → "ab\n"
      if (newline != NULL) {
        char *line = take_line(state, (size_t)(newline - (state->data + state->start)) + 1);

        // 行の確保に失敗したら、状態を消して NULL（中途半端な状態を残さない）。
        if (line == NULL) state_remove(&states, fd);
        return line;
      }
      checked += unchecked;
    }

    // 改行がなかったので読み足す。まず、len の後ろに BUFFER_SIZE 個の空きを作る（fd_state.c）。
    //   1 周目: cap 64 − len 4 = 60 >= 4 → そのまま
    if (!state_reserve(state, (size_t)BUFFER_SIZE)) {
      state_remove(&states, fd);
      return NULL;
    }

    // data[len] から後ろへ、最大 BUFFER_SIZE バイトを読む。ここで処理がカーネルに移る（02-1）。
    // 戻り値は読めたバイト数。ファイルの終わりの近くや pipe では、頼んだ数より少ないことがある。
    //   1 周目: read(fd, data + 4, 4) → 2（"de"。ファイルの残りが 2 バイト）
    //   2 周目: read(fd, data + 6, 4) → 0（EOF）
    // 注: state_reserve が詰めると start と len が変わるが、checked は start から数えているので、そのまま使える。
    ssize_t got = read(fd, state->data + state->len, (size_t)BUFFER_SIZE);

    // −1 は読み取りのエラー（不正な fd など）。状態を消して NULL。
    if (got < 0) {
      state_remove(&states, fd);
      return NULL;
    }

    // 0 は EOF（もう読むものがない）。持ち越しが残っていれば、それが改行のない最後の行。
    //   2 周目: 持ち越し data[3]〜data[5] の "cde" → 3 バイトを返す
    // どちらの場合も、この fd の状態はもう要らないので消す（EOF まで読めば、持ち越しの領域は残らない）。
    if (got == 0) {
      size_t rest = state->len - state->start;
      char *line = rest > 0 ? take_line(state, rest) : NULL;
      state_remove(&states, fd);
      return line;
    }

    // 読めた分だけ len を進め、次の周で、新しく入った部分に改行があるか探す。
    //   1 周目の後: data = "ab\ncde"、len 4 → 6
    state->len += (size_t)got;
  }
}
