// 読む順番 5/5
//   前に読む: src/format.c
//   次に読む: なし（tests/run_tests.sh で動きを確かめる）
//   このファイルが使う: src/format.c の syscall_name
//   このファイルを使う: src/trace.c
//
// -c の集計: システムコールの番号ごとに、回数・エラーの回数・時間を足し、最後に strace -c と同じ形の表を書く。
//
// 【簡略化】時間は「入口の止まりから出口の止まりまで」の経過時間（ft_strace が起きて次を待つまでの時間を含む）。
// strace -c の既定は、子がカーネルで使った CPU の時間に近い値で、意味が違う【推測（strace のコードは読んでいない）】。
// そのため、時間の列は strace と比べられない。回数とエラーの列は、同じ子なら一致するはず（tests の 5）。
#define _GNU_SOURCE
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "ft_strace.h"

void stats_add(struct stats *s, uint64_t nr, int64_t ret, int64_t elapsed_ns) {
  // 1 回ぶんを足す。エラーは、戻り値が −4095〜−1 のとき（format.c と同じ判定）。
  //   例: openat が −2（ENOENT）、40 µs → calls[56] += 1、errors[56] += 1、total_ns[56] += 40000
  if (nr >= MAX_SYSCALL_NR) return;
  s->calls[nr]++;
  if (ret < 0 && ret >= -4095) s->errors[nr]++;
  s->total_ns[nr] += elapsed_ns;
}

static const struct stats *g_sort_stats;  // qsort の比べる関数から見るため

static int by_time_desc(const void *left, const void *right) {
  // 時間の多い順。同じなら回数の多い順、さらに同じなら番号の小さい順（毎回同じ並びにする）。
  int a = *(const int *)left, b = *(const int *)right;
  const struct stats *s = g_sort_stats;
  if (s->total_ns[a] != s->total_ns[b]) return s->total_ns[a] < s->total_ns[b] ? 1 : -1;
  if (s->calls[a] != s->calls[b]) return s->calls[a] < s->calls[b] ? 1 : -1;
  return a - b;
}

void stats_print(const struct stats *s) {
  // 表を標準エラーに書く。
  //   % time     seconds  usecs/call     calls    errors syscall
  //   ------ ----------- ----------- --------- --------- ----------------
  //    61.20    0.000153          38         4         2 openat
  //   …
  //   100.00    0.000250          12        20         2 total
  int used[MAX_SYSCALL_NR];
  int count = 0;
  int64_t total_ns = 0;
  long total_calls = 0, total_errors = 0;
  for (int nr = 0; nr < MAX_SYSCALL_NR; nr++) {
    if (s->calls[nr] == 0) continue;
    used[count++] = nr;
    total_ns += s->total_ns[nr];
    total_calls += s->calls[nr];
    total_errors += s->errors[nr];
  }
  g_sort_stats = s;
  qsort(used, (size_t)count, sizeof used[0], by_time_desc);

  const char *rule = "------ ----------- ----------- --------- --------- ----------------";
  dprintf(2, "%% time     seconds  usecs/call     calls    errors syscall\n%s\n", rule);
  for (int i = 0; i < count; i++) {
    int nr = used[i];
    double percent = total_ns > 0 ? 100.0 * (double)s->total_ns[nr] / (double)total_ns : 0.0;
    double seconds = (double)s->total_ns[nr] / 1e9;
    long usecs_per_call = (long)(s->total_ns[nr] / 1000 / s->calls[nr]);
    // エラーが 0 のときは、strace と同じく空欄にする。
    char errors[24] = "";  // long の最大値（19 桁）と NUL が入る大きさ
    if (s->errors[nr] > 0) snprintf(errors, sizeof errors, "%ld", s->errors[nr]);
    dprintf(2, "%6.2f %11.6f %11ld %9ld %9s %s\n", percent, seconds, usecs_per_call, s->calls[nr], errors,
            syscall_name((uint64_t)nr));
  }
  char errors[24] = "";  // long の最大値（19 桁）と NUL が入る大きさ
  if (total_errors > 0) snprintf(errors, sizeof errors, "%ld", total_errors);
  dprintf(2, "%s\n%6.2f %11.6f %11ld %9ld %9s total\n", rule, 100.0, (double)total_ns / 1e9,
          total_calls > 0 ? (long)(total_ns / 1000 / total_calls) : 0L, total_calls, errors);
}
