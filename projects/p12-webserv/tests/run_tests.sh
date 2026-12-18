#!/usr/bin/env bash
# p12-webserv のテスト。単体テストと、サーバーを起動して tests/clients.py で確かめる。
# 使い方: tests/run_tests.sh <test_units> <webserv>
# サイトを作業用のディレクトリに写して使う（アップロードの書き込みで、リポジトリの中を変えない）。
set -u
units=$(realpath "$1") server=$(realpath "$2")
here=$(dirname "$(realpath "$0")")
work=$(mktemp -d)
status=0
server_pid=
trap '[ -n "$server_pid" ] && kill $server_pid 2>/dev/null; rm -rf "$work"' EXIT

echo "--- 単体テスト"
timeout -k 2 60 "$units" || status=1

echo "--- 設定の誤り"
printf 'server {\n  listen 80;\n  bogus;\n}\n' > "$work/bad.conf"
msg=$(timeout 10 "$server" "$work/bad.conf" 2>&1); st=$?
if [ "$st" -eq 1 ] && [ "$msg" = "config: line 3: unknown directive 'bogus'" ]; then
  echo "  OK   誤りの行を書いて 1 で終わる"
else
  echo "  FAIL 設定の誤り（$st: $msg）"; status=1
fi

echo "--- サーバー"
cp -r "$here/site" "$work/site"
mkdir -p "$work/site/uploads" "$work/site/www/files"
printf 'a\n' > "$work/site/www/files/a.txt"
printf 'b\n' > "$work/site/www/files/<b>.txt"
head -c $((8 * 1024 * 1024)) /dev/urandom > "$work/site/www/big.bin"
# 空いているポートを 2 つ、カーネルに選ばせる（閉じてからサーバーが使うまでの間に、ほかに取られることはまれ）
read -r p1 p2 < <(python3 -c 'import socket
s=[socket.socket() for _ in range(2)]
[x.bind(("127.0.0.1",0)) for x in s]
print(*[x.getsockname()[1] for x in s])')
sed "s/@P1@/$p1/g; s/@P2@/$p2/g" "$here/site/test.conf.in" > "$work/site/test.conf"
"$server" "$work/site/test.conf" > "$work/out" 2> "$work/err" & server_pid=$!
for _ in $(seq 1 50); do [ "$(grep -c listening "$work/out" 2>/dev/null)" -ge 2 ] && break; sleep 0.1; done
if [ "$(grep -c listening "$work/out")" -lt 2 ]; then echo "  FAIL サーバーが起動しない"; cat "$work/err"; exit 1; fi
timeout -k 2 180 python3 "$here/clients.py" "$p1" "$p2" "$server_pid" "$work/site" || status=1

# SIGTERM で、全部を片付けて 0 で終わる（ASan のリーク検出も、このとき動く）
kill -TERM $server_pid
wait $server_pid; st=$?
server_pid=
if [ "$st" -eq 0 ] && ! grep -q -E "ERROR|LeakSanitizer|runtime error" "$work/err"; then
  echo "  OK   SIGTERM で片付けて 0 で終わる（ASan・UBSan・LeakSanitizer の報告なし）"
else
  echo "  FAIL SIGTERM での終わり方（$st）"; head -30 "$work/err"; status=1
fi
[ "$status" -eq 0 ] && echo "p12-webserv: all passed" || echo "p12-webserv: FAILED"
exit $status
