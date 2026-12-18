// 読む順番 4/7
//   前に読む: include/config.hpp
//   次に読む: include/handler.hpp
//   このファイルが使う: include/config.hpp
//   このファイルを使う: src/main.cpp（parse_config）、src/handler.cpp・src/server.cpp（match_location・select_server）
//
// 設定ファイルを、2 段階で読む:
//   1. 字句（tokenize）: 文字の並びを、語・";"・"{"・"}" に切る。語ごとに行の番号を覚える（誤りの知らせに使う）
//   2. 構文（Parser）: 語の並びを、上から順に読んで Config を組み立てる（再帰下降。ブロックの入れ子が 2 段だけなので、
//      関数も server と location の 2 つ）
//
//   例: "server {\n listen 80;\n}"
//   字句: [server:1] [{:1] [listen:2] [80:2] [;:2] [}:3]
#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace cfg {

namespace {

struct Token {
  std::string text;
  int line;
};

// 例: "a b; # c\n{" → [a:1] [b:1] [;:1] [{:2]（"#" から行の終わりまでは読み飛ばす）
std::vector<Token> tokenize(std::string_view text) {
  std::vector<Token> tokens;
  int line = 1;
  std::size_t i = 0;
  while (i < text.size()) {
    char c = text[i];
    if (c == '\n') {
      ++line;
      ++i;
    } else if (std::isspace(static_cast<unsigned char>(c))) {
      ++i;
    } else if (c == '#') {
      while (i < text.size() && text[i] != '\n') ++i;  // "\n" は次の周で数える
    } else if (c == ';' || c == '{' || c == '}') {
      tokens.push_back({std::string(1, c), line});
      ++i;
    } else {
      // 語: 空白・";"・"{"・"}"・"#" の手前まで
      std::size_t start = i;
      while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i])) &&
             std::string_view(";{}#").find(text[i]) == std::string_view::npos)
        ++i;
      tokens.push_back({std::string(text.substr(start, i - start)), line});
    }
  }
  return tokens;
}

class Parser {
 public:
  Parser(std::vector<Token> tokens, std::string base_dir) : tokens_(std::move(tokens)), base_dir_(std::move(base_dir)) {}

  Config parse() {
    Config config;
    while (pos_ < tokens_.size()) {
      const Token& t = next();
      if (t.text == "timeout_ms") {
        config.timeout_ms = static_cast<long>(number(next(), 1, 3'600'000));
        expect(";");
      } else if (t.text == "server") {
        config.servers.push_back(server());
      } else {
        error(t.line, "unknown directive '" + t.text + "'");
      }
    }
    if (config.servers.empty()) error(last_line(), "no server block");
    return config;
  }

 private:
  // server { ... }
  Server server() {
    int open_line = expect("{").line;
    Server s;
    bool has_listen = false;
    for (;;) {
      const Token& t = next();
      if (t.text == "}") break;
      if (t.text == "listen") {
        s.port = static_cast<std::uint16_t>(number(next(), 1, 65535));
        has_listen = true;
        expect(";");
      } else if (t.text == "server_name") {
        s.server_name = word(next());
        expect(";");
      } else if (t.text == "client_max_body_size") {
        s.client_max_body_size = number(next(), 0, 1ULL << 40);
        expect(";");
      } else if (t.text == "error_page") {
        int code = static_cast<int>(number(next(), 400, 599));
        s.error_pages[code] = path(next());
        expect(";");
      } else if (t.text == "location") {
        Location loc = location();
        // 同じ接頭辞の location が 2 つあると、どちらが選ばれるかが書いた順で変わる。誤りにする
        if (std::any_of(s.locations.begin(), s.locations.end(), [&](const Location& l) { return l.prefix == loc.prefix; }))
          error(t.line, "duplicate location '" + loc.prefix + "'");
        s.locations.push_back(std::move(loc));
      } else {
        error(t.line, "unknown directive '" + t.text + "'");
      }
    }
    if (!has_listen) error(open_line, "server without listen");
    return s;
  }

  // location /prefix { ... }
  Location location() {
    const Token& prefix = next();
    if (prefix.text.empty() || prefix.text.front() != '/') error(prefix.line, "location must start with '/'");
    Location loc;
    loc.prefix = prefix.text;
    // 末尾の "/" を外す（"/upload/" と "/upload" を同じに扱う。match_location は区切りで一致を見る）
    while (loc.prefix.size() > 1 && loc.prefix.back() == '/') loc.prefix.pop_back();
    expect("{");
    for (;;) {
      const Token& t = next();
      if (t.text == "}") break;
      if (t.text == "methods") {
        loc.methods.clear();
        // ";" まで、メソッドの名前を読む
        while (peek().text != ";") {
          const Token& m = next();
          if (m.text != "GET" && m.text != "POST" && m.text != "DELETE") error(m.line, "unknown method '" + m.text + "'");
          loc.methods.push_back(m.text);
        }
        if (loc.methods.empty()) error(t.line, "methods needs at least one method");
      } else if (t.text == "root") {
        loc.root = path(next());
      } else if (t.text == "index") {
        loc.index = word(next());
      } else if (t.text == "autoindex") {
        const Token& v = next();
        if (v.text != "on" && v.text != "off") error(v.line, "autoindex must be on or off");
        loc.autoindex = v.text == "on";
      } else if (t.text == "upload_store") {
        loc.upload_store = path(next());
      } else if (t.text == "cgi") {
        const Token& ext = next();
        if (ext.text.size() < 2 || ext.text.front() != '.') error(ext.line, "cgi extension must look like '.py'");
        const Token& interp = next();
        // インタープリターは絶対の場所だけ（PATH から探すと、起動した環境で動くものが変わる）
        if (interp.text.empty() || interp.text.front() != '/') error(interp.line, "cgi interpreter must be an absolute path");
        loc.cgi_ext = ext.text;
        loc.cgi_interpreter = interp.text;
      } else if (t.text == "return") {
        const Token& code = next();
        loc.redirect_status = static_cast<int>(number(code, 300, 308));
        if (loc.redirect_status < 301 || loc.redirect_status == 304 || loc.redirect_status == 305 || loc.redirect_status == 306)
          error(code.line, "return needs 301, 302, 303, 307 or 308");
        loc.redirect_url = word(next());
      } else {
        error(t.line, "unknown directive '" + t.text + "'");
      }
      expect(";");
    }
    return loc;
  }

  const Token& next() {
    if (pos_ >= tokens_.size()) error(last_line(), "unexpected end of file");
    return tokens_[pos_++];
  }
  const Token& peek() {
    if (pos_ >= tokens_.size()) error(last_line(), "unexpected end of file");
    return tokens_[pos_];
  }
  const Token& expect(std::string_view text) {
    const Token& t = next();
    if (t.text != text) error(t.line, "expected '" + std::string(text) + "' but found '" + t.text + "'");
    return t;
  }
  // 値として語を読む（";"・"{"・"}" は値にならない）
  std::string word(const Token& t) {
    if (t.text == ";" || t.text == "{" || t.text == "}") error(t.line, "missing value before '" + t.text + "'");
    return t.text;
  }
  // 数（lo 以上 hi 以下）
  std::uint64_t number(const Token& t, std::uint64_t lo, std::uint64_t hi) {
    std::uint64_t v = 0;
    auto [end, ec] = std::from_chars(t.text.data(), t.text.data() + t.text.size(), v);
    if (ec != std::errc{} || end != t.text.data() + t.text.size() || v < lo || v > hi)
      error(t.line, "invalid number '" + t.text + "'");
    return v;
  }
  // ファイルの場所: 相対なら、設定ファイルのディレクトリを前に付ける
  //   例: base_dir "tests/site/"、"www" → "tests/site/www"
  std::string path(const Token& t) {
    std::string p = word(t);
    return p.front() == '/' ? p : base_dir_ + p;
  }
  int last_line() const { return tokens_.empty() ? 1 : tokens_.back().line; }
  [[noreturn]] static void error(int line, const std::string& message) {
    throw ConfigError("config: line " + std::to_string(line) + ": " + message);
  }

  std::vector<Token> tokens_;
  std::string base_dir_;
  std::size_t pos_ = 0;
};

bool iequals(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

}  // namespace

bool Location::allows(std::string_view method) const {
  return std::find(methods.begin(), methods.end(), method) != methods.end();
}

Config parse_config(std::string_view text, const std::string& base_dir) {
  return Parser(tokenize(text), base_dir).parse();
}

// 例: 接頭辞 "/"・"/upload"・"/cgi-bin"
//   path            | "/"  | "/upload"          | "/cgi-bin" | 選ぶもの
//   "/index.html"   | 一致 | ―                  | ―          | "/"
//   "/upload"       | 一致 | 一致（全体が同じ） | ―          | "/upload"（長い方）
//   "/upload/a.txt" | 一致 | 一致（次が "/"）   | ―          | "/upload"
//   "/uploads"      | 一致 | 不一致（次が "s"） | ―          | "/"
const Location* match_location(const Server& server, std::string_view path) {
  const Location* best = nullptr;
  for (const Location& loc : server.locations) {
    const std::string& p = loc.prefix;
    bool matches = p == "/" ? true
                            : path.substr(0, p.size()) == p && (path.size() == p.size() || path[p.size()] == '/');
    if (matches && (best == nullptr || p.size() > best->prefix.size())) best = &loc;
  }
  return best;
}

// 例: port 8080 に a.test と b.test。host "B.test:8080" → b.test（":8080" を外し、大文字・小文字を区別しない）
//     host "c.test" → 一致なし → 8080 の最初の server（a.test）
const Server& select_server(const Config& config, std::uint16_t port, std::string_view host) {
  std::string_view name = host.substr(0, host.find(':'));
  const Server* first = nullptr;
  for (const Server& s : config.servers) {
    if (s.port != port) continue;
    if (first == nullptr) first = &s;
    if (!s.server_name.empty() && iequals(s.server_name, name)) return s;
  }
  // 呼び出し元は、待っているポートの番号だけを渡す（その番号の server は必ずある）
  return *first;
}

}  // namespace cfg
