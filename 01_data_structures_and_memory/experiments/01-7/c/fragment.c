// 01-7 Investigate: バッチ処理のサーバー。大きなバッチを処理した後、結果の一部（1/64）だけを残して
// 残りは解放したのに、プロセスのメモリ（RSS）が下がらない。
//
// 各レコードは 100 バイトの malloc。残すレコードは、確保した順に 64 件に 1 件。
#define _GNU_SOURCE
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static long rss_mib(void) {
  long pages = 0, resident = 0;
  FILE *f = fopen("/proc/self/statm", "r");
  if (!f || fscanf(f, "%ld %ld", &pages, &resident) != 2) return -1;
  fclose(f);
  return resident * sysconf(_SC_PAGESIZE) / (1 << 20);
}

enum { N = 2 * 1000 * 1000, REC = 100, KEEP_EVERY = 64 };

int main(int argc, char **argv) {
  // 0: そのまま、1: malloc_trim(0)、2: 残すものを複製してから全部解放（誤った修正: RESULTS の訂正を参照）、
  // 3: バッチのレコードを専用のアリーナ（mmap した領域）から確保し、残すものを複製してからアリーナごと munmap
  int mode = argc > 1 ? atoi(argv[1]) : 0;
  printf("開始時 RSS: %ld MiB\n", rss_mib());
  char **recs = malloc(N * sizeof *recs);
  if (!recs) return 1;
  // mode 3: バッチと寿命が同じレコードは、まとめて捨てられる領域から確保する（バッチの終わりに一度で返す）。
  size_t arena_len = (size_t)N * REC;
  char *arena = NULL;
  if (mode == 3) {
    arena = mmap(NULL, arena_len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (arena == MAP_FAILED) return 1;
  }
  for (int i = 0; i < N; i++) {
    recs[i] = mode == 3 ? arena + (size_t)i * REC : malloc(REC);
    if (!recs[i]) return 1;
    memset(recs[i], i & 0xff, REC);  // 実際に書き込んでページを割り当てる
  }
  printf("バッチ処理中 RSS: %ld MiB（%d 件 × %d バイト）\n", rss_mib(), N, REC);

  char **kept = malloc((N / KEEP_EVERY + 1) * sizeof *kept);
  int nk = 0;
  if (mode == 3) {
    for (int i = 0; i < N; i += KEEP_EVERY) {
      kept[nk] = malloc(REC);
      memcpy(kept[nk++], recs[i], REC);
    }
    munmap(arena, arena_len);  // バッチのレコードを一度に OS へ返す
  } else if (mode == 2) {
    // 修正版: 残すレコードを新しく確保して複製し、バッチのレコードは全部解放する。
    // 残すものが連続した新しいブロックに集まり、バッチの領域は丸ごと空く。
    for (int i = 0; i < N; i += KEEP_EVERY) {
      kept[nk] = malloc(REC);
      memcpy(kept[nk++], recs[i], REC);
    }
    for (int i = 0; i < N; i++) free(recs[i]);
  } else {
    for (int i = 0; i < N; i++) {
      if (i % KEEP_EVERY == 0) {
        kept[nk++] = recs[i];
      } else {
        free(recs[i]);
      }
    }
  }
  free(recs);
  printf("1/%d だけ残して解放後 RSS: %ld MiB（残り %d 件 = 約 %d MiB）\n", KEEP_EVERY, rss_mib(), nk,
         nk * REC / (1 << 20) + 1);
  if (mode == 1) {
    malloc_trim(0);
    printf("malloc_trim(0) 後 RSS: %ld MiB\n", rss_mib());
  }
  long check = 0;
  for (int i = 0; i < nk; i++) check += kept[i][0];
  printf("(check=%ld)\n", check);
  return 0;
}
