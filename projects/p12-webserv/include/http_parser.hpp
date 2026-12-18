// 読む順番 1/7（全体の順番と前提は docs/webserv_basics.md の「読む順番」）
//   前に読む: docs/webserv_basics.md
//   次に読む: src/http_parser.cpp
//   このファイルが使う: なし（標準ライブラリだけ）
//   このファイルを使う: src/http_parser.cpp、src/handler.cpp、src/server.cpp、tests/test_units.cpp
//
// HTTP/1.1 の要求の解析の約束（この課題の仕様。変更しない）。
//
// TCP はバイトの流れなので、1 回の recv に要求がちょうど 1 つ入っているとは限らない。
//
//   recv 1 回目  "GET /a HTTP/1.1\r\nHo"                         ← 要求の途中で切れる
//   recv 2 回目  "st: x\r\n\r\nGET /b HTTP/1.1\r\nHost: x\r\n\r\n" ← 1 つ目の残りと、2 つ目（パイプライン）
//
// そこで、解析器は「届いた分だけ渡す → 足りなければ続きを待つ」を繰り返せる形にする（状態を持つ解析器）。
// feed は、1 つの要求の終わりまでしか食べない。食べなかった残り（2 つ目の要求）は、呼び出し元が持ち、
// reset の後でもう一度渡す。
#ifndef WEBSERV_HTTP_PARSER_HPP
#define WEBSERV_HTTP_PARSER_HPP

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace http {

inline constexpr std::size_t kMaxRequestLine = 8192;   // これを超える要求の行は 414
inline constexpr std::size_t kMaxHeaderBytes = 16384;  // これを超えるヘッダ全体は 431

struct Request {
  std::string method;   // "GET" など（大文字・小文字はそのまま）
  std::string target;   // "/a/b?x=1"（%xx はまだ戻さない）
  int minor_version{};  // HTTP/1.0 なら 0、HTTP/1.1 なら 1
  // ヘッダ。名前は小文字にそろえる。届いた順。同じ名前が 2 つ以上あってもそのまま並べる
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;  // chunked なら、つなぎ直した後の本文

  // 名前（小文字）が一致する最初のヘッダの値。なければ nullptr
  const std::string* header(std::string_view lower_name) const;
  // 接続を使い続けるか（HTTP/1.1 で "Connection: close" がない）
  bool keep_alive() const;
};

class RequestParser {
 public:
  enum class Result { NeedMore, Complete, Error };

  // body_limit: ヘッダを読み終えたときに 1 回呼ばれ、本文の上限（バイト）を返す。
  // （上限は server ごとに違い、どの server かは Host を読むまで分からないため、関数で受け取る）
  explicit RequestParser(std::function<std::size_t(const Request&)> body_limit);

  // data を先頭から食べる。consumed に食べたバイト数を入れる（Complete なら、要求の終わりまで）。
  //   NeedMore: data を全部食べたが、要求はまだ終わらない（続きを渡す）
  //   Complete: 要求が 1 つ終わった。request() で読める。data の残り（data.size() − consumed）は次の要求
  //   Error:    誤り。error_status() に 400・413・414・431・501・505 のどれか。この接続では、もう続きを読めない
  // Complete・Error の後に feed を呼ぶ前に、reset を呼ぶ。
  Result feed(std::string_view data, std::size_t& consumed);

  const Request& request() const { return request_; }
  Request& request() { return request_; }
  int error_status() const { return error_status_; }
  // 何か 1 バイトでも食べたか（タイムアウトで 408 を返すか、黙って閉じるかを決める）
  bool started() const { return started_; }
  void reset();

 private:
  enum class State { RequestLine, Headers, Body, ChunkSize, ChunkData, ChunkDataEnd, Trailers, Done, Failed };

  Result fail(int status);
  bool finish_headers();  // ヘッダを読み終えた: 本文の長さの決め方を決める。誤りなら false
  bool parse_request_line(std::string_view line);
  bool parse_header_line(std::string_view line);

  std::function<std::size_t(const Request&)> body_limit_;
  Request request_;
  State state_ = State::RequestLine;
  std::string line_;            // 行の途中まで届いた分
  std::size_t header_bytes_{};  // ヘッダに使ったバイト数（431 の判定）
  std::size_t body_limit_value_{};
  std::size_t remaining_{};  // Body: 残りの本文。ChunkData: 今のかたまりの残り
  int error_status_{};
  bool started_{};
};

// "%41b%2Fc" → "Ab/c"。不正な %（%4・%zz）や %00 なら false
bool percent_decode(std::string_view in, std::string& out);

// target（"/a/../b?x"）の "?" より前を %xx を戻し、区切りごとに確かめる。
// ".." の区切りがある、%xx が不正、"/" で始まらないなら false。成功なら path（戻した後）と query（"?" の後、戻さない）
bool split_target(std::string_view target, std::string& path, std::string& query);

}  // namespace http

#endif
