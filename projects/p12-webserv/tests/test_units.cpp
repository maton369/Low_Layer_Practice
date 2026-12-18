// p12-webserv の単体テスト: 要求の解析器、設定、location の一致、パスの確かめ、CGI の出力の解析。
// ソケットを使わない部分（include/http_parser.hpp・config.hpp・handler.hpp の約束）だけを確かめる。
#include <cstdio>
#include <string>
#include <vector>

#include "config.hpp"
#include "handler.hpp"
#include "http_parser.hpp"

static int g_pass, g_fail;
#define CHECK(name, cond)                                          \
  do {                                                             \
    if (cond) {                                                    \
      ++g_pass;                                                    \
      std::printf("  OK   %s\n", name);                            \
    } else {                                                       \
      ++g_fail;                                                    \
      std::printf("  FAIL %s（%s:%d）\n", name, __FILE__, __LINE__); \
    }                                                              \
  } while (0)

using Result = http::RequestParser::Result;

static http::RequestParser make_parser(std::size_t limit = 1024) {
  return http::RequestParser([limit](const http::Request&) { return limit; });
}

// 全部を 1 回で渡す。結果と食べたバイト数
static Result feed_all(http::RequestParser& p, const std::string& data, std::size_t& consumed) {
  return p.feed(data, consumed);
}

// 1 バイトずつ渡す。Complete・Error で止める。食べた合計を返す
static Result feed_bytewise(http::RequestParser& p, const std::string& data, std::size_t& total) {
  total = 0;
  Result r = Result::NeedMore;
  for (std::size_t i = 0; i < data.size(); ++i) {
    std::size_t c = 0;
    r = p.feed(std::string_view(data).substr(i, 1), c);
    total += c;
    if (r != Result::NeedMore) break;
  }
  return r;
}

// 誤りの状態（1 回で渡したときと、1 バイトずつのときが同じであること）
static int error_of(const std::string& data, std::size_t limit = 1024) {
  auto a = make_parser(limit), b = make_parser(limit);
  std::size_t c1 = 0, c2 = 0;
  Result r1 = feed_all(a, data, c1);
  Result r2 = feed_bytewise(b, data, c2);
  if (r1 != Result::Error || r2 != Result::Error) return 0;
  return a.error_status() == b.error_status() ? a.error_status() : -1;
}

static void parser_tests() {
  std::printf("--- 要求の解析\n");
  {
    std::string req = "POST /up?x=1 HTTP/1.1\r\nHost: a.test\r\nContent-Type:  text/plain \r\nContent-Length: 5\r\n\r\nhello";
    auto a = make_parser(), b = make_parser();
    std::size_t c1 = 0, c2 = 0;
    Result r1 = feed_all(a, req, c1);
    Result r2 = feed_bytewise(b, req, c2);
    const http::Request& q = a.request();
    CHECK("Content-Length の本文: 1 回で渡すと完成し、全部を食べる", r1 == Result::Complete && c1 == req.size());
    CHECK("1 バイトずつ渡しても、同じ要求になる",
          r2 == Result::Complete && c2 == req.size() && b.request().body == "hello" && b.request().target == "/up?x=1");
    CHECK("名前は小文字、値の前後の空白は除く",
          q.header("content-type") && *q.header("content-type") == "text/plain" && q.method == "POST" && q.minor_version == 1);
  }
  {
    std::string two = "GET /a HTTP/1.1\r\nHost: x\r\n\r\nGET /b HTTP/1.1\r\nHost: x\r\n\r\n";
    auto p = make_parser();
    std::size_t c = 0;
    Result r = p.feed(two, c);
    bool first = r == Result::Complete && c == two.size() / 2 && p.request().target == "/a";
    p.reset();
    std::size_t c2 = 0;
    Result r2 = p.feed(std::string_view(two).substr(c), c2);
    CHECK("パイプライン: 1 つ目の終わりまでしか食べず、残りで 2 つ目が読める",
          first && r2 == Result::Complete && p.request().target == "/b");
  }
  {
    std::string req =
        "POST /u HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n"
        "5;ext=1\r\nhello\r\n6\r\n world\r\n0\r\nX-Trailer: t\r\n\r\nNEXT";
    auto a = make_parser(), b = make_parser();
    std::size_t c1 = 0, c2 = 0;
    Result r1 = feed_all(a, req, c1);
    Result r2 = feed_bytewise(b, req, c2);
    CHECK("chunked: 拡張と trailer を読み飛ばし、本文をつなぐ。後ろの NEXT は食べない",
          r1 == Result::Complete && a.request().body == "hello world" && c1 == req.size() - 4);
    CHECK("chunked を 1 バイトずつ", r2 == Result::Complete && b.request().body == "hello world" && c2 == c1);
  }
  {
    std::string req = "\r\nGET / HTTP/1.0\nHost: x\n\n";
    auto p = make_parser();
    std::size_t c = 0;
    Result r = p.feed(req, c);
    CHECK("前の空行を読み飛ばし、LF だけの行も受け付ける。HTTP/1.0 は使い続けない",
          r == Result::Complete && p.request().minor_version == 0 && !p.request().keep_alive());
  }
  {
    auto p = make_parser();
    std::size_t c = 0;
    p.feed("GET / HTTP/1.1\r\nHost: x\r\nConnection: foo, Close\r\n\r\n", c);
    CHECK("Connection: foo, Close → 使い続けない", !p.request().keep_alive());
    auto q = make_parser();
    q.feed("GET / HTTP/1.1\r\nHost: x\r\n\r\n", c);
    CHECK("HTTP/1.1 は既定で使い続ける", q.request().keep_alive());
  }
  {
    auto p = make_parser();
    std::size_t c = 0;
    Result r = p.feed("GET / HT", c);
    CHECK("途中まで: NeedMore、started は真", r == Result::NeedMore && c == 8 && p.started());
    auto q = make_parser();
    CHECK("何も渡していなければ started は偽", !q.started());
  }

  CHECK("要求の行の空白が 2 つ → 400", error_of("GET  / HTTP/1.1\r\nHost: x\r\n\r\n") == 400);
  CHECK("target が / で始まらない → 400", error_of("GET http://x/ HTTP/1.1\r\nHost: x\r\n\r\n") == 400);
  CHECK("版が HTTP/2.0 → 505", error_of("GET / HTTP/2.0\r\nHost: x\r\n\r\n") == 505);
  CHECK("版の形が違う → 400", error_of("GET / HTTX/1.1\r\nHost: x\r\n\r\n") == 400);
  CHECK("Host がない（HTTP/1.1）→ 400", error_of("GET / HTTP/1.1\r\n\r\n") == 400);
  CHECK("Host が 2 つ → 400", error_of("GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n") == 400);
  CHECK("名前と : の間に空白 → 400", error_of("GET / HTTP/1.1\r\nHost : x\r\n\r\n") == 400);
  CHECK("行の折り返し（obs-fold）→ 400", error_of("GET / HTTP/1.1\r\nHost: x\r\nX-A: 1\r\n  2\r\n\r\n") == 400);
  CHECK("Content-Length と Transfer-Encoding の両方 → 400（要求の密輸）",
        error_of("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 3\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n") == 400);
  CHECK("値の違う Content-Length が 2 つ → 400",
        error_of("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 3\r\nContent-Length: 4\r\n\r\nabcd") == 400);
  CHECK("Content-Length が数でない → 400", error_of("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: -1\r\n\r\n") == 400);
  CHECK("chunked 以外の Transfer-Encoding → 501",
        error_of("POST / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: gzip\r\n\r\n") == 501);
  CHECK("かたまりの大きさが 16 進でない → 400",
        error_of("POST / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n") == 400);
  CHECK("本文が上限を超える（Content-Length）→ 413、本文を読む前に",
        error_of("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 11\r\n\r\n", 10) == 413);
  CHECK("本文が上限を超える（chunked、かたまりの合計）→ 413",
        error_of("POST / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n6\r\nabcdef\r\n6\r\n", 10) == 413);
  CHECK("要求の行が 8192 バイトを超える → 414", error_of("GET /" + std::string(9000, 'a')) == 414);
  CHECK("ヘッダ全体が 16384 バイトを超える → 431",
        error_of("GET / HTTP/1.1\r\nHost: x\r\n" + std::string(20, 'X') + ": " + std::string(17000, 'v')) == 431);
  {
    // 上限は、ヘッダを読み終えたときに Host から決める（server ごとに違うため）
    http::RequestParser p([](const http::Request& r) {
      const std::string* h = r.header("host");
      return h && *h == "big" ? std::size_t{100} : std::size_t{2};
    });
    std::size_t c = 0;
    Result r = p.feed("POST / HTTP/1.1\r\nHost: big\r\nContent-Length: 50\r\n\r\n" + std::string(50, 'z'), c);
    CHECK("本文の上限を、Host を見てから決める", r == Result::Complete && p.request().body.size() == 50);
  }
  {
    auto p = make_parser();
    std::size_t c = 0;
    p.feed("GET / HTTP/2.0\r\n", c);
    Result again = p.feed("more", c);
    CHECK("誤りの後は、reset まで Error のまま", again == Result::Error && p.error_status() == 505);
  }
}

static void path_tests() {
  std::printf("--- パス\n");
  std::string out, path, query;
  CHECK("%xx を戻す", http::percent_decode("a%20b%2Fc", out) && out == "a b/c");
  CHECK("不正な %（%4・%zz）と %00 は false",
        !http::percent_decode("ab%4", out) && !http::percent_decode("%zz", out) && !http::percent_decode("a%00b", out));
  CHECK("target を path と query に分ける",
        http::split_target("/a/b%20c?x=1&y", path, query) && path == "/a/b c" && query == "x=1&y");
  CHECK(".. の区切りを拒む", !http::split_target("/a/../b", path, query) && !http::split_target("/..", path, query));
  CHECK("%2e%2e も、戻してから拒む", !http::split_target("/%2e%2E/etc/passwd", path, query));
  CHECK("%2F..%2F も拒む", !http::split_target("/a%2F..%2Fb", path, query));
  CHECK("名前の一部の .. は許す（a..b、..x）", http::split_target("/a..b/..x", path, query) && path == "/a..b/..x");
}

static const char* kConfig = R"(
# テスト用
timeout_ms 1500;
server {
  listen 8080;
  server_name a.test;
  client_max_body_size 100;
  error_page 404 errors/404.html;
  location / { root www; index index.html; }
  location /upload/ { methods GET POST DELETE; root up; upload_store up; }
  location /cgi-bin { methods GET POST; root cgi; cgi .py /usr/bin/python3; }
}
server {
  listen 8080;
  server_name b.test;
  location / { return 301 http://a.test/; }
}
server { listen 9090; location / { root other; autoindex on; } }
)";

static std::string config_error(const std::string& text) {
  try {
    cfg::parse_config(text, "");
  } catch (const cfg::ConfigError& e) {
    return e.what();
  }
  return "";
}

static void config_tests() {
  std::printf("--- 設定\n");
  cfg::Config c = cfg::parse_config(kConfig, "site/");
  const cfg::Server& a = c.servers.at(0);
  CHECK("最上位と server の値", c.timeout_ms == 1500 && c.servers.size() == 3 && a.port == 8080 &&
                                    a.client_max_body_size == 100 && a.error_pages.at(404) == "site/errors/404.html");
  const cfg::Location& up = a.locations.at(1);
  CHECK("location: 末尾の / を外し、ファイルの場所に設定のディレクトリを付ける",
        up.prefix == "/upload" && up.root == "site/up" && up.allows("DELETE") && !a.locations.at(0).allows("POST"));
  CHECK("cgi と return", a.locations.at(2).cgi_ext == ".py" && c.servers.at(1).locations.at(0).redirect_status == 301);

  CHECK("誤り: 知らない指示（行の番号）", config_error("server {\n listen 80;\n foo 1;\n}") == "config: line 3: unknown directive 'foo'");
  CHECK("誤り: ; がない", config_error("server {\n listen 80\n}").find("line 3: expected ';'") != std::string::npos);
  CHECK("誤り: listen がない", config_error("server {\n}") == "config: line 1: server without listen");
  CHECK("誤り: ポートの範囲", config_error("server { listen 70000; }").find("invalid number '70000'") != std::string::npos);
  CHECK("誤り: 知らないメソッド", config_error("server { listen 1; location / { methods PUT; } }").find("unknown method") != std::string::npos);
  CHECK("誤り: ファイルの途中で終わる", config_error("server { listen 1;").find("unexpected end of file") != std::string::npos);
  CHECK("誤り: 同じ location が 2 つ", config_error("server { listen 1; location /a {} location /a/ {} }").find("duplicate") != std::string::npos);
  CHECK("誤り: インタープリターが相対", config_error("server { listen 1; location / { cgi .py python3; } }").find("absolute") != std::string::npos);

  std::printf("--- location と server の選び方\n");
  auto prefix_of = [&](const char* p) {
    const cfg::Location* l = cfg::match_location(a, p);
    return l ? l->prefix : std::string("(なし)");
  };
  CHECK("一番長い接頭辞を選ぶ", prefix_of("/upload/a.txt") == "/upload" && prefix_of("/upload") == "/upload");
  CHECK("区切りの位置で一致を見る（/uploads は /upload に一致しない）", prefix_of("/uploads") == "/");
  CHECK("Host で server を選ぶ（ポートを外し、大文字・小文字を区別しない）",
        cfg::select_server(c, 8080, "B.TEST:8080").server_name == "b.test");
  CHECK("一致しない Host は、そのポートの最初の server",
        cfg::select_server(c, 8080, "zzz").server_name == "a.test" && cfg::select_server(c, 9090, "a.test").port == 9090);
}

static void handler_tests() {
  std::printf("--- 応答の組み立て\n");
  web::Response r;
  r.status = 200;
  r.headers.emplace_back("Content-Type", "text/plain");
  r.body = "hello";
  CHECK("頭: 状態の行・ヘッダ・Content-Length・空行",
        web::serialize_head(r, false) ==
            "HTTP/1.1 200 OK\r\nServer: webserv\r\nContent-Type: text/plain\r\nContent-Length: 5\r\n\r\n");
  web::Response nc;
  nc.status = 204;
  std::string head = web::serialize_head(nc, true);
  CHECK("204 には Content-Length を付けない。close なら Connection: close",
        head.find("Content-Length") == std::string::npos && head.find("Connection: close\r\n") != std::string::npos);
  CHECK("HTML の特別な文字を逃がす", web::html_escape("<a href=\"x\">&'") == "&lt;a href=&quot;x&quot;&gt;&amp;&#39;");

  web::Response cgi = web::parse_cgi_output("Status: 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 999\r\n\r\nnope");
  bool has_length = false;
  for (auto& [n, v] : cgi.headers) has_length = has_length || n == "Content-Length";
  CHECK("CGI: Status を状態に、子の Content-Length は捨てる", cgi.status == 404 && cgi.body == "nope" && !has_length);
  CHECK("CGI: Location だけなら 302", web::parse_cgi_output("Location: /x\n\n").status == 302);
  CHECK("CGI: 空行がなければ 502", web::parse_cgi_output("hello").status == 502);
  CHECK("CGI: Status が数でなければ 502", web::parse_cgi_output("Status: abc\n\n").status == 502);

  http::Request q;
  q.method = "POST";
  q.minor_version = 1;
  q.body = "abc";
  q.headers = {{"host", "a.test"}, {"user-agent", "t"}, {"content-type", "text/plain"}, {"proxy", "evil"}};
  std::vector<std::string> env =
      web::cgi_environment(q, web::CgiRequest{"/usr/bin/python3", "x.py", "/cgi-bin/x.py", "k=v"}, "a.test", 8080, "127.0.0.1");
  auto has = [&](const std::string& kv) {
    for (auto& e : env)
      if (e == kv) return true;
    return false;
  };
  bool proxy = false;
  for (auto& e : env) proxy = proxy || e.rfind("HTTP_PROXY=", 0) == 0;
  CHECK("CGI の環境変数", has("REQUEST_METHOD=POST") && has("QUERY_STRING=k=v") && has("CONTENT_LENGTH=3") &&
                              has("CONTENT_TYPE=text/plain") && has("HTTP_USER_AGENT=t") && has("SERVER_PORT=8080") &&
                              has("GATEWAY_INTERFACE=CGI/1.1"));
  CHECK("Proxy ヘッダは HTTP_PROXY にしない（httpoxy）", !proxy);
}

int main() {
  parser_tests();
  path_tests();
  config_tests();
  handler_tests();
  std::printf("p12-webserv units: %d/%d cases passed\n", g_pass, g_pass + g_fail);
  return g_fail == 0 ? 0 : 1;
}
