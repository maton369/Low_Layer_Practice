#!/usr/bin/env bash
# docs/git_history.md の実演。dash（labs/oss/dash.git。scripts/fetch_oss.sh で取得）と、このリポジトリの履歴を調べる。
# 実行: docker compose run --rm lab bash projects/p44-git_history/demo/run_demo.sh
D=/work/labs/oss/dash.git; R=/work; P=/work/projects/p44-git_history
git config --global --add safe.directory '*' 2>/dev/null

echo "########## 1. blame: evalpipe の各行は、どのコミットで今の形になったか（行数の多い順）"
cd $D && git describe --tags
start=$(grep -n '^evalpipe(union node \*n, int flags)' src/eval.c | cut -d: -f1)
git blame -s -L "$start,+45" src/eval.c | cut -d' ' -f1 | sort | uniq -c | sort -rn | while read -r cnt h; do
  printf '%3d 行  %-9s %s\n' "$cnt" "$h" "$(git log -1 --date=short --format='%ad %s' "${h#^}")"; done
echo "（^ が付いたコミットは境界: このリポジトリに、それより前の履歴がない）"

echo "########## 2. log -L: evalpipe 関数だけの変更の履歴と、変更の理由"
end=$(awk -v s="$start" 'NR>s && /^}/ {print NR; exit}' src/eval.c)
git log -L "$start,$end:src/eval.c" -s --date=short --format='%h %ad %s' | grep -E '^[0-9a-f]{7} '
git show -s --format='%n%w(0,4,4)%B' da534b7 | head -10

echo "########## 3. evalcommand（コマンドを 1 つ実行する関数）の変更の数と、最近の 5 つ"
cs=$(grep -n '^evalcommand(union node \*cmd, int flags)' src/eval.c | cut -d: -f1)
ce=$(awk -v s="$cs" 'NR>s && /^}/ {print NR; exit}' src/eval.c)
echo "evalcommand は ${cs}〜${ce} 行目（$((ce - cs + 1)) 行）"
echo "関数名で指定した場合（:evalcommand:）: $(git log -L ':evalcommand:src/eval.c' -s --format='%h' | grep -cE '^[0-9a-f]{7}$') コミット"
echo "行番号で指定した場合（${cs},${ce}）: $(git log -L "${cs},${ce}:src/eval.c" -s --format='%h' | grep -cE '^[0-9a-f]{7}$') コミット"
git log -L "${cs},${ce}:src/eval.c" -s --date=short --format='%h %ad %s' | grep -E '^[0-9a-f]{7} ' | head -5

echo "########## 4. log -S: 文字列 vfork( の数が変わったコミットと、vfork を使い始めた理由"
git log -S'vfork(' --date=short --format='%h %ad %s' -- src/
git show -s --format='%n%w(0,4,4)%B' e94a964 | head -22
git show --stat --format='' e94a964 | tail -8

echo "########## 5. このリポジトリ: p01 の Makefile の foreach（全部をまとめてコンパイルする規則）はいつ入り、いつ消えたか"
cd $R && git log -S'$(foreach s,$(SRCS)' --date=short --format='%h %ad %s' -- projects/p01-libft/Makefile | cut -c1-110

echo "########## 6. bisect: 40 コミットのうち、どれが計算を壊したか"
bash $P/demo/make_bisect_repo.sh /tmp/bisect-demo > /dev/null
cd /tmp/bisect-demo
git log --oneline | sed -n '1p;$p' | sed 's/^/  /'
echo "--- 最新は悪い（10 までの和が 55 にならない）、最初は良い"
git bisect start HEAD "$(git rev-list --max-parents=0 HEAD)" > /dev/null
git bisect run bash $P/demo/check_sum.sh 2>&1 | grep -E "is the first bad commit|^    sum:|running" | sed 's/running .*check_sum.sh/判定を実行/' | head -12
echo "--- 最初の悪いコミットの差分"
git bisect view --stat -p -1 2>/dev/null | grep -E '^[-+] +for' 
git bisect reset > /dev/null
