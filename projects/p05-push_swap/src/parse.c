// 読む順番 4/7（全体の順番と依存は docs/push_swap_basics.md の「読む順番」）
//   前に読む: src/ops.c
//   次に読む: src/sort_small.c
//   このファイルが使う: p01-libft の ft_isdigit
//   このファイルを使う: src/main.c（parse_ranks）
//
// 引数を整数として検査し、値を「順位」（0〜n−1）に置き換える。
// 順位にすると、並べ替えの後の位置がそのまま値になり、範囲で分ける（sort.c）のも「順位 < n/3」で済む（SUBJECT.md の問い 3）。
//
//   例: 引数 "40" "-7" "15" → 値 40・−7・15 → 順位 2・0・1（自分より小さい値の数）
#include <limits.h>
#include <stdlib.h>

#include "libft.h"
#include "push_swap.h"

static int parse_int(const char *s, int *out) {
  // s 全体が「符号 1 つまで + 数字 1 つ以上」で、int の範囲なら 0。それ以外は −1。
  //
  // 以下の行ごとの例: s = "-2147483649"（int の範囲の外）

  size_t i = 0;
  int negative = 0;

  // 符号。'-' なら負。
  if (s[i] == '-' || s[i] == '+') negative = (s[i++] == '-');

  // 数字が 1 つもない（""・"+"・"-"）なら不正。
  if (!ft_isdigit(s[i])) return -1;

  // 負の側で数える（p01 の ft_atoi と同じ理由）。long で持ち、int の範囲を出たら不正。
  //   ... 214748364 × 10 − 9 = −2147483649 < INT_MIN → 不正
  long value = 0;
  while (ft_isdigit(s[i])) {
    value = value * 10 - (s[i++] - '0');
    if (value < INT_MIN) return -1;
  }

  // 数字の後ろに何か残っていたら不正（"1a" など）。
  if (s[i] != '\0') return -1;

  // 正なら符号を戻す。2147483648 は INT_MAX を超えるので不正。
  if (!negative) value = -value;
  if (value > INT_MAX) return -1;
  *out = (int)value;
  return 0;
}

int parse_ranks(int argc, char **argv, int **ranks) {
  // argv[1]〜argv[argc − 1] を順位の配列にする。不正な引数か重複があれば −1、確保の失敗は −2。
  //
  // 以下の行ごとの例: argv = {"push_swap", "40", "-7", "15"}

  // 要素の数。3
  size_t n = (size_t)(argc - 1);

  // 値と順位の箱。
  int *values = malloc(n * sizeof *values);
  int *result = malloc(n * sizeof *result);
  if (values == NULL || result == NULL) {
    free(values);
    free(result);
    return -2;
  }

  // すべての引数を整数にする。values = {40, −7, 15}
  for (size_t i = 0; i < n; i++)
    if (parse_int(argv[i + 1], &values[i]) != 0) {
      free(values);
      free(result);
      return -1;
    }

  // 順位 = 自分より小さい値の数。同じ値があれば重複で不正。
  // O(n²) の数え方だが、n は数百なので十分（ソートしてから二分探索すれば O(n log n)）。
  //   40: −7 と 15 が小さい → 2
  //   −7: なし → 0
  //   15: −7 が小さい → 1
  for (size_t i = 0; i < n; i++) {
    int smaller = 0;
    for (size_t j = 0; j < n; j++) {
      if (j != i && values[j] == values[i]) {
        free(values);
        free(result);
        return -1;
      }
      if (values[j] < values[i]) smaller++;
    }
    result[i] = smaller;
  }

  // 値はもう使わない。順位の箱を呼び出し側に渡す（free は呼び出し側）。
  free(values);
  *ranks = result;
  return 0;
}
