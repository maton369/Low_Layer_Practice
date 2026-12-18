#!/usr/bin/env bash
# docs/minishell_basics.md の観測: 同じスクリプトを minishell・bash・dash で動かし、strace -f でシステムコールを比べる。
# 実行: docker compose run --rm lab bash projects/p09-minishell/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
make -s minishell || exit 1
out=$(mktemp -d)
shells="$PWD/minishell bash"
command -v dash > /dev/null && shells="$shells dash"

# show <題> <スクリプトの中身>: 各シェルで動かし、選んだシステムコールだけを並べる
show() {
  printf '%s\n' "$2" > "$out/s.sh"
  echo "===== $1"
  for sh in $shells; do
    echo "--- $(basename "$sh")"
    strace -f -o "$out/trace" -e trace=pipe2,memfd_create,openat,clone,clone3,vfork,execve,dup2,dup3,wait4 \
      "$sh" "$out/s.sh" > /dev/null 2>&1 < /dev/null
    # ライブラリの読み込み（openat の .so と /etc/ld.so.cache）と、シェル自身の最初の execve は省く
    grep -v -E '\.so|ld\.so\.cache|locale|gconv|/proc/|/dev/tty|terminfo|exited|resumed|^[0-9]+ +execve\("[^"]*(minishell|bash|dash)"' "$out/trace" \
      | sed -E 's/^[0-9]+ +//; s/0x[0-9a-f]+/0x…/g' | cut -c1-110 | head -14
  done
}

show "1. here document（cat << E）" 'cat << E
hello
E'
show "2. パイプ（echo hi | cat）" 'echo hi | cat'
show "3. 組み込みのリダイレクト（echo hi > f）" 'echo hi > f'
rm -f f
rm -rf "$out"
