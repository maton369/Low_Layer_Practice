// 読む順番 5/5（全体の順番と依存は docs/hexdump_basics.md の「読む順番」）
//   前に読む: src/dump.c
//   次に読む: なし（p04 はここで終わり。次の課題は p05-push_swap）
//   このファイルが使う: src/dump.c（dump_init・dump_feed・dump_finish）、p01-libft の ft_putstr_fd
//   このファイルを使う: なし（プログラムの入口）
//
// ft_hexdump [file...]。引数のファイルを順に開いて読み、1 本の入力として dump.c に渡す。引数がなければ標準入力。
// 開けない・読めないファイルは標準エラーに書いて飛ばし、終了コードを 1 にする（hexdump -C と同じ）。
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "hexdump.h"
#include "libft.h"

// 1 回の read で頼むバイト数。16 の倍数でなくてもよい（dump_feed が行の途中を覚えている）。
#define READ_SIZE 65536

static void report(const char *name, int err) {
  // "ft_hexdump: <名前>: <理由>" を標準エラー（fd 2）に書く。理由の文は strerror が errno の番号から作る。
  //   例: name = "nope"、err = ENOENT → "ft_hexdump: nope: No such file or directory"
  ft_putstr_fd("ft_hexdump: ", 2);
  ft_putstr_fd(name, 2);
  ft_putstr_fd(": ", 2);
  ft_putstr_fd(strerror(err), 2);
  ft_putstr_fd("\n", 2);
}

static int dump_fd(t_dump *dump, int fd, const char *name) {
  // fd を最後まで読み、読んだ分を dump に渡す。読み取りのエラーなら報告して −1、最後まで読めたら 0。
  //
  // 以下の行ごとの例: 17 バイトのファイル

  // 読んだバイトを入れる箱。64 KiB をスタックに置く（main のスタック（既定 8 MiB）に十分収まる）。
  unsigned char buf[READ_SIZE];

  for (;;) {
    // 最大 64 KiB を読む。ファイルなら 17、次は 0（EOF）。pipe や端末では、そのとき届いている分だけ返る。
    ssize_t got = read(fd, buf, sizeof buf);

    // 0 は EOF。このファイルは終わり。
    if (got == 0) return 0;

    // −1 はエラー（ディレクトリを読もうとした、など）。errno に理由の番号が入っている。
    if (got < 0) {
      report(name, errno);
      return -1;
    }

    // 読めた分を行の組み立てへ。17 バイト → 1 行（16 バイト）を出し、1 バイトが line に残る。
    dump_feed(dump, buf, (size_t)got);
  }
}

int main(int argc, char **argv) {
  // 以下の行ごとの例: ft_hexdump nope one（nope は存在しない、one は "A" の 1 バイト）

  // 行の組み立ての状態と出力の箱（64 KiB を含むので static にして、スタックを大きく使わない）。
  static t_dump dump;
  dump_init(&dump);

  // 終了コード。どれかのファイルで失敗したら 1。
  int status = 0;

  // 1 つでも読めたファイルがあるか（全部失敗したときのメッセージのため）。
  int any_opened = 0;

  // 引数がなければ標準入力（fd 0）を読む。
  if (argc < 2) {
    if (dump_fd(&dump, 0, "stdin") != 0) status = 1;
    any_opened = 1;
  }

  // 引数のファイルを順に処理する。
  //   i = 1   "nope"   open が −1（ENOENT）→ 報告して status = 1、次へ
  //   i = 2   "one"    open が 3 → 読んで dump に "A" を渡す → close
  for (int i = 1; i < argc; i++) {
    // 読み取り専用で開く。成功すると fd（小さい整数）、失敗すると −1 と errno。
    int fd = open(argv[i], O_RDONLY);
    if (fd < 0) {
      report(argv[i], errno);
      status = 1;
      continue;
    }
    any_opened = 1;

    // 読む。読み取りのエラーでも、それまでに読んだ分は dump に入ったまま（hexdump と同じく、続きのファイルへ進む）。
    if (dump_fd(&dump, fd, argv[i]) != 0) status = 1;
    close(fd);
  }

  // 1 つも開けなかったら、hexdump と同じ文を標準エラーに書く。出力は何もない。
  if (!any_opened) ft_putstr_fd("ft_hexdump: all input file arguments failed\n", 2);

  // 最後の行と全体の長さを書き、出力を書き出す。"00000000  41 … |A|" と "00000001"
  dump_finish(&dump);

  // nope で失敗しているので 1。
  return status;
}
