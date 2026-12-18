// 読む順番 6/6
//   前に読む: src/monitor.c
//   次に読む: なし（tests/run_tests.sh で動きを確かめる）
//   このファイルが使う: pthread_create・pthread_join、src/table.c・philosopher.c・monitor.c
//   このファイルを使う: なし（プログラムの入口）
//
// philo <人数> <死ぬまでの ms> <食べる ms> <眠る ms> [各自が食べる回数]
//
//   メインのスレッド ─ table_init ─ 哲学者のスレッドを n 個起動 ─ monitor（止まるまで見張る）─ 全員を join ─ 片付け
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>

#include "philo.h"

int main(int argc, char **argv) {
  struct table t;
  if (table_init(&t, argc, argv) != 0) {
    fprintf(stderr, "usage: philo number time_to_die time_to_eat time_to_sleep [must_eat]\n");
    return 1;
  }
  // 開始の時刻は、スレッドを起動する前に決める（全員の last_meal = 0 が、この時刻を指す）。
  t.start = now_ms();
  int started = 0;
  for (int i = 0; i < t.count; i++) {
    if (pthread_create(&t.philosophers[i].thread, NULL, philosopher_main, &t.philosophers[i]) != 0) break;
    started++;
  }
  if (started == t.count) {
    monitor(&t);
  } else {
    // スレッドを作れなかった: 起動した分を止めてから終わる
    pthread_mutex_lock(&t.print_lock);
    t.stopped = 1;
    pthread_mutex_unlock(&t.print_lock);
  }
  for (int i = 0; i < started; i++) pthread_join(t.philosophers[i].thread, NULL);
  table_destroy(&t);
  return started == t.count ? 0 : 1;
}
