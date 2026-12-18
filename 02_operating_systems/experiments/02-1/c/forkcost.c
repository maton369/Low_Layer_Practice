// 02-1 Step 3: fork の時間は、親のメモリの大きさでどう変わるか。
// fork は子のためにページテーブルを複製する（Linux は中身をすぐにはコピーしない: copy-on-write、02-5 で扱う）。
#define _POSIX_C_SOURCE 200809L
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

static double now_us(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}

int main(void) {
  size_t sizes_mib[] = {0, 64, 512, 2048};
  for (size_t i = 0; i < sizeof sizes_mib / sizeof *sizes_mib; i++) {
    size_t n = sizes_mib[i] << 20;
    char *mem = n ? malloc(n) : NULL;
    if (n && !mem) return 1;
    if (n) memset(mem, 1, n);  // 実際にページを割り当てる
    double best_fork = 1e30, best_spawn = 1e30;
    for (int r = 0; r < 5; r++) {
      double t0 = now_us();
      pid_t pid = fork();
      if (pid == 0) _exit(0);  // 子はすぐ終わる
      waitpid(pid, NULL, 0);
      double t1 = now_us();
      // posix_spawn: fork + exec をまとめた API。glibc は親のページテーブルを複製しない方法（vfork 相当の clone）を使う
      char *argv[] = {"true", NULL};
      if (posix_spawnp(&pid, "true", NULL, NULL, argv, environ) != 0) return 1;
      waitpid(pid, NULL, 0);
      double t2 = now_us();
      if (t1 - t0 < best_fork) best_fork = t1 - t0;
      if (t2 - t1 < best_spawn) best_spawn = t2 - t1;
    }
    printf("親のメモリ %5zu MiB: fork+exit+wait %8.1f µs   posix_spawn(true)+wait %8.1f µs\n", sizes_mib[i],
           best_fork, best_spawn);
    free(mem);
  }
  return 0;
}
