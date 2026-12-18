// 読む順番 1/6（全体の順番と前提は docs/philo_basics.md の「読む順番」）
//   前に読む: docs/philo_basics.md
//   次に読む: src/clock.c
//   このファイルが使う: pthread
//   このファイルを使う: src/ のすべての .c
//
// 食卓の状態の型。どの値を、どの mutex が守るかを、ここに集めて書く（並行処理の誤りの多くは「守る人が決まって
// いない値」から起きる）。
//
//   値                          守る mutex                書く人                 読む人
//   forks[i]（フォーク i）       forks[i] そのもの          哲学者 i と i+1         —
//   philosophers[i].last_meal   philosophers[i].meal_lock  哲学者 i（食べ始めに）   見張り（main）
//   philosophers[i].meals       philosophers[i].meal_lock  哲学者 i               見張り
//   stopped                     print_lock                 見張り                 全員（書く前に）
//   標準出力                     print_lock                 全員                   —
//
// stopped を print_lock で守るのは、「死んだ」を書いた後に、ほかの哲学者が 1 行も書かないことを保証するため。
// 「止まっているか見る」と「書く」を同じ mutex の中で行えば、その間に止まることはない。
#ifndef PHILO_H
#define PHILO_H

#include <pthread.h>
#include <stdint.h>

struct table;

struct philosopher {
  int id;                    // 1 から n（出力に使う番号）
  pthread_t thread;
  pthread_mutex_t *first;    // 先に取るフォーク（番号の小さい方。デッドロックを防ぐ。philosopher.c）
  pthread_mutex_t *second;   // 後に取るフォーク
  pthread_mutex_t meal_lock;
  int64_t last_meal;         // 最後に食べ始めた時刻（開始からの ms）
  int meals;                 // 食べ終えた回数
  struct table *table;
};

struct table {
  int count;                 // 哲学者の人数（= フォークの数）
  int64_t time_to_die;       // 食べ始めてからこの ms のうちに次を食べ始めなければ死ぬ
  int64_t time_to_eat;
  int64_t time_to_sleep;
  int must_eat;              // 全員がこの回数食べたら終わる。−1 なら終わらない
  int64_t start;             // 開始の時刻（単調な時計の ms）
  int stopped;               // 1 なら、もう誰も書かない（print_lock で守る）
  pthread_mutex_t print_lock;
  pthread_mutex_t *forks;
  struct philosopher *philosophers;
};

// clock.c
int64_t now_ms(void);
int64_t elapsed_ms(const struct table *t);
void nap_us(long microseconds);
void sleep_ms(struct table *t, int64_t duration);

// table.c
int table_init(struct table *t, int argc, char **argv);
void table_destroy(struct table *t);
int announce(struct philosopher *p, const char *what);
int is_stopped(struct table *t);

// philosopher.c
void *philosopher_main(void *arg);

// monitor.c
void monitor(struct table *t);

#endif
