// incore.c: ファイルのページのうち、ページキャッシュにあるものを数える（util-linux の fincore の代わり。コンテナに無いため）。
//
// 読む順番
//   前: docs/read.md の 2 節（ページキャッシュは、ファイルごとの xarray に folio を並べたもの）
//   使われる: examples/run_observe.sh の 1 節（外れの回の前に、本当にキャッシュから消えたかを確かめる）
//
// 使い方: incore <ファイル>   出力: "<キャッシュにあるページ数> <全部のページ数>"
//
// 仕組み: ファイルを mmap し、mincore(2) で 1 ページずつ「メモリにあるか」を聞く。
//   mmap はページを読み込まない（触るまでページフォルトは起きない）ので、数えるだけでキャッシュは変わらない。
//
//   例: 1 MiB のファイル、ページの大きさ 4096 → 256 ページ。vec[i] の最下位ビットが 1 = キャッシュにある
//
//   vec:  [1][1][0][0] … [0]     → "2 256"
//          0  1  2  3     255
#define _DEFAULT_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s FILE\n", argv[0]);
        return 2;
    }
    int fd = open(argv[1], O_RDONLY);
    if (fd < 0) {
        perror("open");
        return 1;
    }
    struct stat st;
    if (fstat(fd, &st) < 0 || st.st_size == 0) {
        fprintf(stderr, "empty or unreadable file\n");
        return 1;
    }
    long page_size = sysconf(_SC_PAGESIZE);
    size_t length = (size_t)st.st_size;
    size_t pages = (length + (size_t)page_size - 1) / (size_t)page_size;

    void *map = mmap(NULL, length, PROT_READ, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    unsigned char *vec = malloc(pages);
    if (vec == NULL || mincore(map, length, vec) < 0) {
        perror("mincore");
        return 1;
    }
    size_t resident = 0;
    for (size_t i = 0; i < pages; i++) {
        resident += vec[i] & 1;
    }
    printf("%zu %zu\n", resident, pages);

    free(vec);
    munmap(map, length);
    close(fd);
    return 0;
}
