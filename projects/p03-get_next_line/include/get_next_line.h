// p03-get_next_line: fd から 1 行ずつ読む。仕様は SUBJECT.md。このヘッダは変更しない。
#ifndef GET_NEXT_LINE_H
#define GET_NEXT_LINE_H

// 1 回の read(2) で読むバイト数。コンパイル時に -D BUFFER_SIZE=n で変えられる（テストは 1〜1000 万で試す）。
#ifndef BUFFER_SIZE
#define BUFFER_SIZE 42
#endif

// fd の次の 1 行を返す。行は末尾の '\n' を含む（ファイルの最後の行に '\n' がなければ含まない）。
// 返す文字列は malloc したもので、呼び出し側が free する。
// 読む行がもうない（EOF）か、エラー（read の失敗、不正な fd、確保の失敗）なら NULL。
// 発展: 複数の fd を交互に読んでも、それぞれの続きを正しく返す。
char *get_next_line(int fd);

#endif
