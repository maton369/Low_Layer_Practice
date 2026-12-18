// 読む順番 2/7
//   前に読む: include/http_parser.hpp
//   次に読む: include/config.hpp
//   このファイルが使う: include/http_parser.hpp
//   このファイルを使う: src/server.cpp（接続ごとに 1 つ持つ）、src/handler.cpp（split_target）、tests/test_units.cpp
//
// 要求の解析器。状態の移り変わり（RFC 9112 の形を、行と長さで読む）:
//
//   RequestLine ──行──> Headers ──空行──> finish_headers ─┬─ 本文なし ──────────────> Done
//                        （行ごとに 1 つ）                 ├─ Content-Length ─> Body ──> Done
//                                                         └─ chunked ──> ChunkSize ─┬─ 0 ──> Trailers ──空行──> Done
//                                                                ↑                  └─ n ──> ChunkData（n バイト）
//                                                                └──── 空行 ──── ChunkDataEnd <─┘
//   どの状態でも、誤り → Failed（error_status に応答の状態）
//
// 行を読む状態（RequestLine・Headers・ChunkSize・ChunkDataEnd・Trailers）では、"\n" までを line_ に貯める。
// 長さを読む状態（Body・ChunkData）では、残りのバイト数（remaining_）だけ本文に足す。
#include "http_parser.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace http {

namespace {

// RFC 9110 5.6.2 の tchar: メソッドとヘッダの名前に使える文字
bool is_tchar(unsigned char c) {
  if (std::isalnum(c)) return true;
  // 英数字のほかに、この 15 文字だけ
  return std::string_view("!#$%&'*+-.^_`|~").find(static_cast<char>(c)) != std::string_view::npos;
}

bool is_token(std::string_view s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return is_tchar(static_cast<unsigned char>(c)); });
}

// 前後の空白（SP・HTAB。RFC の OWS）を除く
//   例: "  a b \t" → "a b"
std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

std::string to_lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

// 10 進の数（数字だけ。空・符号・桁あふれは false）
//   例: "1048576" → 1048576、"12a" → false、"-1" → false
bool parse_decimal(std::string_view s, std::size_t& out) {
  if (s.empty()) return false;
  auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
  return ec == std::errc{} && end == s.data() + s.size();
}

int hex_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

const std::string* Request::header(std::string_view lower_name) const {
  for (const auto& [name, value] : headers)
    if (name == lower_name) return &value;
  return nullptr;
}

bool Request::keep_alive() const {
  // HTTP/1.0 は、この課題では使い続けない（1.0 の "Connection: keep-alive" は扱わない。SUBJECT の「接続」）
  if (minor_version == 0) return false;
  // "Connection: close" または "Connection: foo, Close" → 使い続けない（名前の並びなので、"," で区切って比べる）
  for (const auto& [name, value] : headers) {
    if (name != "connection") continue;
    std::string_view rest = value;
    while (!rest.empty()) {
      std::size_t comma = rest.find(',');
      if (to_lower(trim(rest.substr(0, comma))) == "close") return false;
      rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
    }
  }
  return true;
}

RequestParser::RequestParser(std::function<std::size_t(const Request&)> body_limit)
    : body_limit_(std::move(body_limit)) {}

void RequestParser::reset() {
  // 次の要求のために、最初の状態に戻す（Keep-Alive で同じ接続の次の要求を読む前に呼ばれる）
  request_ = Request{};
  state_ = State::RequestLine;
  line_.clear();
  header_bytes_ = 0;
  body_limit_value_ = 0;
  remaining_ = 0;
  error_status_ = 0;
  started_ = false;
}

RequestParser::Result RequestParser::fail(int status) {
  // 誤りを記録する。Failed からは抜けない（区切りが分からなくなったので、この接続ではもう読まない）
  state_ = State::Failed;
  error_status_ = status;
  return Result::Error;
}

// 例: data = "GET /a HTTP/1.1\r\nHost: x\r\n\r\nGET /b"（42 バイト。後ろの 6 バイトは 2 つ目の要求）
//
//   回 | 状態         | 読んだもの                | consumed | 次の状態
//   1  | RequestLine  | "GET /a HTTP/1.1"（+\r\n）| 17       | Headers
//   2  | Headers      | "Host: x"（+\r\n）        | 26       | Headers
//   3  | Headers      | ""（空行）                | 28       | finish_headers → 本文なし → Done → Complete を返す
//   残りの "GET /b"（consumed 28 から後ろ）は食べない。呼び出し元が reset の後に渡し直す
RequestParser::Result RequestParser::feed(std::string_view data, std::size_t& consumed) {
  consumed = 0;
  if (state_ == State::Failed) return Result::Error;
  if (state_ == State::Done) return Result::Complete;
  while (consumed < data.size()) {
    started_ = true;
    std::string_view rest = data.substr(consumed);

    // 長さで読む状態: 残りのバイト数だけ、本文に足す
    //   例: remaining_ 5、rest "hel"（3 バイト）→ body に "hel"、remaining_ 2、全部食べて NeedMore
    if (state_ == State::Body || state_ == State::ChunkData) {
      std::size_t take = std::min(remaining_, rest.size());
      request_.body.append(rest.substr(0, take));
      remaining_ -= take;
      consumed += take;
      if (remaining_ > 0) continue;  // rest を全部食べた。while を抜けて NeedMore
      if (state_ == State::Body) {
        state_ = State::Done;
        return Result::Complete;
      }
      state_ = State::ChunkDataEnd;  // かたまりの後ろの CRLF を待つ
      continue;
    }

    // 行で読む状態: "\n" までを line_ に足す
    std::size_t newline = rest.find('\n');
    std::size_t piece = newline == std::string_view::npos ? rest.size() : newline;
    // 行の長さの上限は、"\n" を見つける前に確かめる（"\n" を送ってこない相手に、メモリを使わせ続けないため）
    std::size_t limit = state_ == State::RequestLine ? kMaxRequestLine : kMaxHeaderBytes;
    if (line_.size() + piece > limit) return fail(state_ == State::RequestLine ? 414 : 431);
    if ((state_ == State::Headers || state_ == State::Trailers) && header_bytes_ + line_.size() + piece > kMaxHeaderBytes)
      return fail(431);
    line_.append(rest.substr(0, piece));
    if (newline == std::string_view::npos) {
      consumed = data.size();  // 行の途中で data が尽きた。続きを待つ
      break;
    }
    consumed += newline + 1;  // "\n" も食べる
    // 行の終わりは CRLF。LF だけも受け付ける（RFC 9112 2.2）ので、末尾の "\r" があれば外す
    std::string line = std::move(line_);
    line_.clear();
    if (!line.empty() && line.back() == '\r') line.pop_back();

    switch (state_) {
      case State::RequestLine:
        // 要求の行の前の空行は読み飛ばす（RFC 9112 2.2。前の要求の本文の後に、余分な CRLF を送る相手がいる）
        if (line.empty()) break;
        if (!parse_request_line(line)) return Result::Error;
        state_ = State::Headers;
        break;
      case State::Headers:
        header_bytes_ += line.size() + 2;
        if (!line.empty()) {
          if (!parse_header_line(line)) return Result::Error;
          break;
        }
        // 空行: ヘッダの終わり
        if (!finish_headers()) return Result::Error;
        if (state_ == State::Done) return Result::Complete;
        break;
      case State::ChunkSize: {
        // "1a;name=value" → 0x1a。";" から後ろ（拡張）は読み飛ばす
        std::string_view size_text = trim(std::string_view(line).substr(0, line.find(';')));
        if (size_text.empty() || size_text.size() > 15) return fail(400);  // 15 桁の 16 進まで（桁あふれを防ぐ）
        std::size_t size = 0;
        for (char c : size_text) {
          int v = hex_value(c);
          if (v < 0) return fail(400);
          size = size * 16 + static_cast<std::size_t>(v);
        }
        if (size == 0) {
          state_ = State::Trailers;  // 最後のかたまり。後ろに trailer が続き、空行で終わる
          break;
        }
        // chunked の本文も上限で切る（Content-Length がないので、届きながら数える）
        if (request_.body.size() + size > body_limit_value_) return fail(413);
        remaining_ = size;
        state_ = State::ChunkData;
        break;
      }
      case State::ChunkDataEnd:
        // かたまりの後ろは、空の行（CRLF）でなければならない
        if (!line.empty()) return fail(400);
        state_ = State::ChunkSize;
        break;
      case State::Trailers:
        header_bytes_ += line.size() + 2;
        if (!line.empty()) break;  // trailer は読み飛ばす
        state_ = State::Done;
        return Result::Complete;
      default:
        return fail(500);  // ここには来ない（長さで読む状態は上で扱った）
    }
  }
  return Result::NeedMore;
}

// 例: "GET /a?x=1 HTTP/1.1" → method "GET"、target "/a?x=1"、minor_version 1
//     "GET /a HTTP/2.0" → 505、"GET a HTTP/1.1" → 400、"GET  /a HTTP/1.1"（空白 2 つ）→ 400
bool RequestParser::parse_request_line(std::string_view line) {
  // ちょうど 1 つの空白で、3 つに分かれる
  std::size_t sp1 = line.find(' ');
  if (sp1 == std::string_view::npos) return fail(400), false;
  std::size_t sp2 = line.find(' ', sp1 + 1);
  if (sp2 == std::string_view::npos || line.find(' ', sp2 + 1) != std::string_view::npos) return fail(400), false;
  std::string_view method = line.substr(0, sp1);
  std::string_view target = line.substr(sp1 + 1, sp2 - sp1 - 1);
  std::string_view version = line.substr(sp2 + 1);
  if (!is_token(method)) return fail(400), false;
  // target は "/" で始まる形（origin-form）だけ。制御文字は許さない
  if (target.empty() || target.front() != '/') return fail(400), false;
  if (std::any_of(target.begin(), target.end(), [](char c) { return static_cast<unsigned char>(c) <= 0x20 || c == 0x7f; }))
    return fail(400), false;
  // "HTTP/" 数字 "." 数字。形が違えば 400、形は合うが 1.0・1.1 以外なら 505
  if (version.size() != 8 || version.substr(0, 5) != "HTTP/" || !std::isdigit(static_cast<unsigned char>(version[5])) ||
      version[6] != '.' || !std::isdigit(static_cast<unsigned char>(version[7])))
    return fail(400), false;
  if (version[5] != '1' || (version[7] != '0' && version[7] != '1')) return fail(505), false;
  request_.method = method;
  request_.target = target;
  request_.minor_version = version[7] - '0';
  return true;
}

// 例: "Content-Type:  text/plain " → {"content-type", "text/plain"}
//     "Host : x"（":" の前に空白）→ 400、" folded"（行頭が空白 = 折り返し）→ 400
bool RequestParser::parse_header_line(std::string_view line) {
  // 前の行の続き（obs-fold）は受け付けない（RFC 9112 5.2: 400 で拒んでよい。区切りの解釈が分かれる元になる）
  if (line.front() == ' ' || line.front() == '\t') return fail(400), false;
  std::size_t colon = line.find(':');
  if (colon == std::string_view::npos) return fail(400), false;
  std::string_view name = line.substr(0, colon);
  // 名前は tchar だけ。":" の前の空白も、ここで弾かれる（RFC 9112 5.1: 400 で拒まなければならない）
  if (!is_token(name)) return fail(400), false;
  std::string_view value = trim(line.substr(colon + 1));
  if (std::any_of(value.begin(), value.end(), [](char c) { return c == '\0' || c == '\r'; })) return fail(400), false;
  request_.headers.emplace_back(to_lower(name), std::string(value));
  return true;
}

// ヘッダを読み終えた。本文の長さの決め方（なし・Content-Length・chunked）を決める。
//   例: "Content-Length: 5" だけ → Body、remaining_ 5
//       "Transfer-Encoding: chunked" と "Content-Length: 5" の両方 → 400（下の注意）
bool RequestParser::finish_headers() {
  std::size_t host_count = 0, te_count = 0;
  bool has_length = false;
  std::size_t length = 0;
  std::string te;
  for (const auto& [name, value] : request_.headers) {
    if (name == "host") ++host_count;
    if (name == "transfer-encoding") {
      ++te_count;
      te = to_lower(value);
    }
    if (name == "content-length") {
      std::size_t v = 0;
      if (!parse_decimal(value, v)) return fail(400), false;
      // 値の違う Content-Length が 2 つ → どちらを信じるかで、前後の機械と区切りがずれる（RFC 9112 6.3）
      if (has_length && v != length) return fail(400), false;
      has_length = true;
      length = v;
    }
  }
  // HTTP/1.1 では Host がちょうど 1 つ（RFC 9112 3.2）
  if (request_.minor_version == 1 && host_count != 1) return fail(400), false;
  if (request_.minor_version == 0 && host_count > 1) return fail(400), false;
  // 両方あるとき: 前に置かれた機械（プロキシ）が Content-Length で、このサーバーが chunked で区切ると、
  // 1 つの要求の本文の中に、2 つ目の要求を隠せる（要求の密輸。request smuggling）。この課題では拒む。
  if (te_count > 0 && has_length) return fail(400), false;
  if (te_count > 1 || (te_count == 1 && te != "chunked")) return fail(501), false;

  body_limit_value_ = body_limit_(request_);
  if (te_count == 1) {
    state_ = State::ChunkSize;
    return true;
  }
  if (length > body_limit_value_) return fail(413), false;  // 本文を読む前に断る
  if (length == 0) {
    state_ = State::Done;
    return true;
  }
  remaining_ = length;
  state_ = State::Body;
  return true;
}

// 例: "a%20b" → "a b"、"%2e%2E" → ".."、"%4" → false、"%00" → false（ファイル名の途中で文字列が終わる）
bool percent_decode(std::string_view in, std::string& out) {
  out.clear();
  for (std::size_t i = 0; i < in.size(); ++i) {
    if (in[i] != '%') {
      out += in[i];
      continue;
    }
    if (i + 2 >= in.size()) return false;  // "%" の後ろに 2 文字ない（例: "ab%4" の i = 2 → 4 >= 4）
    int hi = hex_value(in[i + 1]), lo = hex_value(in[i + 2]);
    if (hi < 0 || lo < 0) return false;
    char c = static_cast<char>(hi * 16 + lo);
    if (c == '\0') return false;
    out += c;
    i += 2;
  }
  return true;
}

// 例: "/a/b%20c?x=1" → path "/a/b c"、query "x=1"
//     "/%2e%2e/etc/passwd" → false（戻すと "/../etc/passwd"。戻した後で確かめるので見つかる）
bool split_target(std::string_view target, std::string& path, std::string& query) {
  if (target.empty() || target.front() != '/') return false;
  std::size_t q = target.find('?');
  query = q == std::string_view::npos ? std::string{} : std::string(target.substr(q + 1));
  if (!percent_decode(target.substr(0, q), path)) return false;
  // 区切りごとに ".." を探す。"%2e%2e" や "%2F" を戻した後に確かめないと、"%2e%2e" が素通りする
  //   例: "/a/../b" の区切り: "" "a" ".." "b" → ".." があるので false
  std::size_t start = 0;
  while (start <= path.size()) {
    std::size_t slash = path.find('/', start);
    std::size_t end = slash == std::string::npos ? path.size() : slash;
    if (path.compare(start, end - start, "..") == 0) return false;
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  return true;
}

}  // namespace http
