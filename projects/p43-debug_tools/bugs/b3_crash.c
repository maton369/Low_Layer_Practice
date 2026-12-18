// 不具合 3: NULL の先を読んで落ちる（セグメンテーション違反）。調べる道具: コアダンプと gdb。
// 設定の行 "key=value" を読む。'=' のない行で落ちる。-DFIXED で直した版になる。
#include <stdio.h>
#include <string.h>

static void parse_line(const char *line) {
  // 例: line = "port=8080" → key "port"、value "8080"
  //     line = "debug"     → '=' がない

  // '=' の位置を探す。なければ NULL（番地 0）。
  const char *eq = strchr(line, '=');

#ifdef FIXED
  // '=' がなければ、その行を飛ばす。
  if (eq == NULL) {
    printf("飛ばす: %s\n", line);
    return;
  }
#endif

  // '=' の次の文字から値。eq が NULL だと、番地 1 を読むことになる → OS がプロセスを止める（SIGSEGV）
  const char *value = eq + 1;
  printf("key の長さ %d、value %s（先頭の文字 %c）\n", (int)(eq - line), value, value[0]);
}

int main(void) {
  const char *lines[] = {"port=8080", "host=localhost", "debug", "timeout=30"};
  for (int i = 0; i < 4; i++) parse_line(lines[i]);
  return 0;
}
