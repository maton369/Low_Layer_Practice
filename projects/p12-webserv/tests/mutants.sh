#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p12-webserv の中で。1 つの版に 30 秒ほどかかる）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
san="-fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer"
loop=../p26-event_loop
cc -std=c17 -g -O1 $san -I$loop/include -c -o "$work/event_loop.o" $loop/src/event_loop.c || exit 1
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
  [ $? -eq 0 ] || { echo "  ??   $name: 置き換える文字列が見つからない（解答の書き方が変わった）"; return; }
  local core="$work/src/http_parser.cpp $work/src/config.cpp $work/src/handler.cpp"
  local flags="-std=c++20 -g -O1 $san -Iinclude -I$loop/include -Wno-unused"
  g++ $flags -o "$work/test_units" $core tests/test_units.cpp &&
    g++ $flags -o "$work/webserv" $core "$work/src/server.cpp" "$work/src/main.cpp" "$work/event_loop.o" ||
    { echo "  ?? $name: ビルドできない"; return; }
  if timeout 400 tests/run_tests.sh "$work/test_units" "$work/webserv" > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c '^ *FAIL ' "$work/log") 項目で失敗 → $(grep '^ *FAIL ' "$work/log" | head -1 | sed 's/^ *FAIL //')"
  fi
}
mutant "Content-Length と chunked の両方を受け付ける" http_parser.cpp \
  "if (te_count > 0 && has_length) return fail(400), false;" "if (false) return fail(400), false;"
mutant "chunked の本文を上限で切らない" http_parser.cpp \
  "if (request_.body.size() + size > body_limit_value_) return fail(413);" ""
mutant ".. の区切りを拒まない" http_parser.cpp \
  'if (path.compare(start, end - start, "..") == 0) return false;' ""
mutant "location の一致で区切りを見ない" config.cpp \
  " && (path.size() == p.size() || path[p.size()] == '/')" ""
mutant "パイプラインの残りを捨てる" server.cpp \
  "c.in.erase(0, consumed);" "c.in.clear();"
mutant "要求を待つ期限を、届いたバイトで延ばす（slowloris を切れない）" server.cpp \
  "if (r == http::RequestParser::Result::NeedMore) return;" \
  "if (r == http::RequestParser::Result::NeedMore) { if (consumed > 0) c.deadline = loop_now() + config_.timeout_ms; return; }"
mutant "CGI の期限で子を止めない" server.cpp \
  "  Connection* c = cgi->conn;
  ::kill(cgi->pid, SIGKILL);" "  Connection* c = cgi->conn;"
