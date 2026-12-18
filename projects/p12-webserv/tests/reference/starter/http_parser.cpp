// p12-webserv のスターター: 要求の解析器（include/http_parser.hpp の約束）。
// 中身はまだない。src/http_parser.cpp を、この形から書く（make validate は、この版でテストが失敗することを確かめる）。
//
// 書く順番の目安（HINTS.md）:
//   1. percent_decode・split_target（単体テストの「パス」）
//   2. 要求の行とヘッダ（Content-Length の本文まで）
//   3. 1 バイトずつ渡されても同じになるように、行の途中を line_ に貯める
//   4. chunked、上限（413・414・431）、Host・Content-Length・Transfer-Encoding の確かめ
#include "http_parser.hpp"

namespace http {

const std::string* Request::header(std::string_view lower_name) const {
  for (const auto& [name, value] : headers)
    if (name == lower_name) return &value;
  return nullptr;
}

bool Request::keep_alive() const { return false; }  // TODO

RequestParser::RequestParser(std::function<std::size_t(const Request&)> body_limit) : body_limit_(std::move(body_limit)) {}

void RequestParser::reset() {
  request_ = Request{};
  state_ = State::RequestLine;
  line_.clear();
  header_bytes_ = body_limit_value_ = remaining_ = 0;
  error_status_ = 0;
  started_ = false;
}

RequestParser::Result RequestParser::fail(int status) {
  state_ = State::Failed;
  error_status_ = status;
  return Result::Error;
}

RequestParser::Result RequestParser::feed(std::string_view data, std::size_t& consumed) {
  consumed = data.size();  // TODO: 状態ごとに、行か長さで読む
  return fail(400);
}

bool RequestParser::finish_headers() { return false; }                          // TODO
bool RequestParser::parse_request_line(std::string_view) { return false; }      // TODO
bool RequestParser::parse_header_line(std::string_view) { return false; }       // TODO

bool percent_decode(std::string_view, std::string&) { return false; }            // TODO
bool split_target(std::string_view, std::string&, std::string&) { return false; }  // TODO

}  // namespace http
