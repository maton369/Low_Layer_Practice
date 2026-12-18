#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# root が要る（tests/run_tests.sh と同じ）。1 つの版に 1 分ほどかかる。
# 実行: docker compose --profile priv run --rm --user root lab-priv bash -c 'cd projects/p16-ping && tests/mutants.sh'
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags="-std=c17 -Wall -Wextra -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude -Wno-unused"
mutant() {
  local name=$1 file=$2 from=$3 to=$4
  rm -rf "$work/src"; cp -r src "$work/src"
  python3 - "$work/src/$file" "$from" "$to" <<'PY'
import sys
path, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path).read()
assert text.count(old) == 1, old
open(path, "w").write(text.replace(old, new))
PY
  [ $? -eq 0 ] || { echo "  ??   $name: 置き換える文字列が見つからない"; return; }
  cc $flags -o "$work/test_units" "$work/src/icmp.c" "$work/src/stats.c" tests/test_units.c &&
    cc $flags -o "$work/ft_ping" "$work/src/icmp.c" "$work/src/stats.c" "$work/src/ft_ping.c" ||
    { echo "  ??   $name: ビルドできない"; return; }
  if timeout -k 5 400 tests/run_tests.sh "$work/test_units" "$work/ft_ping" > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c '^ *FAIL ' "$work/log") 項目で失敗 → $(grep -m1 '^ *FAIL ' "$work/log" | sed 's/^ *FAIL //')"
  fi
}
mutant "チェックサムで桁上がりを足し戻さない" icmp.c \
  "  sum = (sum & 0xffff) + (sum >> 16);
  sum = (sum & 0xffff) + (sum >> 16);" "  sum &= 0xffff;"
mutant "raw で IP のヘッダを 20 バイトと決めつける" icmp.c \
  "parse_icmp(pkt + hlen, len - hlen, 1, id, out);" "parse_icmp(pkt + 20, len - 20, 1, id, out);"
mutant "raw で id を確かめない（ほかのプロセスの応答も数える）" icmp.c \
  "if (check_id && be16(icmp + 4) != id) return;  // ほかのプロセスの ping への応答" ""
mutant "重複を見分けない" stats.c \
  "int dup = (s->seen[seq / 8] & bit) != 0;" "int dup = 0;"
mutant "答えがそろっても、届いている重複を読み続ける" ft_ping.c \
  "    if (p->opt->count && p->st.received + p->st.errors >= p->opt->count) return;" ""
mutant "ping ソケットの誤りの列を読まない" ft_ping.c \
  "    if (pfd.revents & POLLERR) receive_errors(&p);" ""
mutant "応答がないときの空行を書かない" stats.c \
  "    APPEND(\"\\n\");
  }" "  }"
