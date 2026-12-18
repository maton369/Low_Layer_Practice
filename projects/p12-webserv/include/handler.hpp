// 読む順番 5/7
//   前に読む: src/config.cpp
//   次に読む: src/handler.cpp
//   このファイルが使う: include/http_parser.hpp、include/config.hpp
//   このファイルを使う: src/handler.cpp、src/server.cpp、tests/test_units.cpp
//
// 要求 1 つから、何を返すかを決める部分。ソケットにもイベントループにも触れない（関心の分離: 接続の状態は
// src/server.cpp が持ち、ここは「要求 → 応答」の決め方だけを持つ。そのため単体テストで確かめられる）。
//
//   handle_request(server, request)
//     ├─ Respond: 応答がもう決まった（本文は文字列か、開いたファイル）
//     └─ Cgi:     子プロセスを起動して、その出力から応答を作る（起動と待ち合わせは server.cpp）
#ifndef WEBSERV_HANDLER_HPP
#define WEBSERV_HANDLER_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config.hpp"
#include "http_parser.hpp"

namespace web {

// fd の持ち主（p28 の Unique と同じ考え方）。デストラクタで close する。コピーできず、ムーブで持ち主が移る
class UniqueFd {
 public:
  UniqueFd() = default;
  explicit UniqueFd(int fd) : fd_(fd) {}
  UniqueFd(const UniqueFd&) = delete;
  UniqueFd& operator=(const UniqueFd&) = delete;
  UniqueFd(UniqueFd&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
  UniqueFd& operator=(UniqueFd&& other) noexcept {
    reset(std::exchange(other.fd_, -1));
    return *this;
  }
  ~UniqueFd() { reset(); }
  int get() const { return fd_; }
  explicit operator bool() const { return fd_ >= 0; }
  void reset(int fd = -1);

 private:
  int fd_ = -1;
};

struct Response {
  int status = 200;
  std::vector<std::pair<std::string, std::string>> headers;  // Content-Length・Connection は serialize_head が足す
  std::string body;          // file が空のときの本文
  UniqueFd file;             // 開いたファイル（大きいファイルを、少しずつ読んで送るため）
  std::size_t file_size = 0;

  std::size_t content_length() const { return file ? file_size : body.size(); }
};

struct CgiRequest {
  std::string interpreter;  // "/usr/bin/python3"
  std::string script_path;  // "tests/site/cgi-bin/echo.py"（ファイルの場所）
  std::string script_name;  // "/cgi-bin/echo.py"（URL のパス）
  std::string query;        // "x=1"
};

struct Action {
  enum class Kind { Respond, Cgi };
  Kind kind = Kind::Respond;
  Response response;
  CgiRequest cgi;
};

// 要求に対して何をするかを決める。ファイルを開く・書く・消すのは、この中でその場で行う（SUBJECT「接続」の最後）
Action handle_request(const cfg::Server& server, const http::Request& request);

// 誤りの応答。error_page があればその中身、なければ短い HTML
Response error_response(const cfg::Server& server, int status);

// 状態の行とヘッダ（空行まで）。Content-Length を足す（204 には付けない）。close なら "Connection: close" を足す
std::string serialize_head(const Response& response, bool close);

const char* reason_phrase(int status);
std::string html_escape(std::string_view s);

// CGI の子の標準出力から応答を作る。ヘッダの終わり（空行）がない、Status が不正なら 502
Response parse_cgi_output(std::string_view output);

// CGI に渡す環境変数（"NAME=value" の並び。RFC 3875 4.1）
std::vector<std::string> cgi_environment(const http::Request& request, const CgiRequest& cgi,
                                         const std::string& server_name, unsigned port, const std::string& remote_addr);

}  // namespace web

#endif
