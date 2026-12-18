#!/usr/bin/env bash
# git bisect の練習用のリポジトリを作る。sum.c（1 から n までの和）を 40 回少しずつ変えたコミットのうち、
# 1 つだけが計算を壊す（範囲の終わりを 1 つ少なくする）。どれが壊したかは、作った後に bisect で探す。
# 使い方: make_bisect_repo.sh <作る場所>
set -eu
dir=$1
rm -rf "$dir"; mkdir -p "$dir"; cd "$dir"
git init -q
git config user.email demo@example.invalid
git config user.name demo
broken_at=27  # 何番目のコミットで壊すか（bisect で当てる答え。資料の中で答え合わせをする）
for i in $(seq 1 40); do
  if [ "$i" -lt "$broken_at" ]; then end="i <= n"; else end="i < n"; fi
  cat > sum.c <<C
// 1 から n までの和を表示する（版 $i）
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
  long n = argc > 1 ? atol(argv[1]) : 10, total = 0;
  for (long i = 1; $end; i++) total += i;
  printf("%ld\n", total);  /* comment $i */
  return 0;
}
C
  git add sum.c
  git commit -q -m "sum: change $i"
done
git log --oneline | wc -l
