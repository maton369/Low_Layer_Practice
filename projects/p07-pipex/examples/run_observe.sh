#!/usr/bin/env bash
# docs/pipex_basics.md の「観測の実演」。bash と pipex のシステムコールの列を strace -f で比べる。
# 実行: docker compose run --rm lab bash projects/p07-pipex/examples/run_observe.sh
cd /work/projects/p07-pipex || exit 1
make -s >/dev/null || exit 1
mkdir -p build && cd build || exit 1
printf 'apple\nbanana\napple pie\n' > in.txt
filter() { grep -E "pipe2|clone|dup2|dup3|execve|wait4|openat\(AT_FDCWD, \"(in|out)" | grep -v ENOENT | sed -E 's/^([0-9]+) +/[\1] /; s/, 0x[0-9a-f]+.*\) = /) = /; s/(execve\("[^"]*", \[[^]]*\]).*/\1, …)/' ; }
echo "===== pipex"
strace -f -o pipex.trace ../pipex in.txt "grep apple" "wc -l" out.txt; echo "終了コード $?、out.txt: $(cat out.txt)"
filter < pipex.trace
echo "===== bash -c '< in.txt grep apple | wc -l > out.txt'"
strace -f -o bash.trace bash -c '< in.txt grep apple | wc -l > out.txt'; echo "終了コード $?"
filter < bash.trace
echo "===== 終了コード"
seq 1 100000 > big.txt
printf '#!/bin/sh\necho x\n' > noexec.sh; chmod 644 noexec.sh
../pipex in.txt cat nosuchcmd123 out.txt; echo "pipex: cmd2 が見つからない → $?"
../pipex in.txt cat ./noexec.sh out.txt; echo "pipex: cmd2 に実行権がない → $?"
../pipex big.txt cat "head -n 1" out.txt; echo "pipex: cat | head -n 1 → $?"
bash -c 'cat big.txt | head -n 1 > /dev/null; echo "bash: cat | head -n 1 の各コマンドの終了コード（PIPESTATUS）→ ${PIPESTATUS[*]}"'
../pipex nofile.txt cat "echo still-runs" out.txt; echo "pipex: 入力ファイルがない → $?、out.txt = $(cat out.txt)"
bash -c 'yes | head -n 1 > /dev/null; echo "bash: yes | head -n 1 の PIPESTATUS → ${PIPESTATUS[*]}（141 = 128 + 13 = SIGPIPE）"'
../pipex big.txt yes "head -n 1" out.txt; echo "pipex: yes | head -n 1 → $?（最後のコマンド head の終了コード）"
# SIGPIPE（13 番）を無視していると、書き手は止められずに EPIPE のエラーになる。無視している印（SigIgn の 0x1000 のビット）がないことを確かめる。
grep SigIgn /proc/$$/status | sed 's/^/このシェルが無視しているシグナル /'
