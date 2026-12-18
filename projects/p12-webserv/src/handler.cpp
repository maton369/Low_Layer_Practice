// 読む順番 6/7
//   前に読む: include/handler.hpp
//   次に読む: src/server.cpp
//   このファイルが使う: include/handler.hpp、stat・open・opendir・unlink（POSIX）
//   このファイルを使う: src/server.cpp、tests/test_units.cpp
//
// 要求 → 応答の決め方。順番（SUBJECT の「応答」）:
//
//   target を分ける（%xx を戻し、".." を拒む）─ 失敗 → 400
//   メソッドを知っているか ─ いいえ → 501
//   location を選ぶ ─ なし → 404
//   return があるか ─ はい → 転送
//   location がメソッドを許すか ─ いいえ → 405（Allow を付ける）
//   ファイルの場所 = root + （パス − 接頭辞）
//   CGI の拡張子か ─ はい（GET・POST）→ Cgi
//   GET → ファイル・ディレクトリ／ POST → アップロード／ DELETE → 消す
#include "handler.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <climits>
#include <cstdlib>

namespace web {

void UniqueFd::reset(int fd) {
  if (fd_ >= 0) ::close(fd_);
  fd_ = fd;
}

namespace {

bool ends_with(std::string_view s, std::string_view suffix) {
  return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

// 拡張子から Content-Type（知らない拡張子は、ただのバイト列として返す）
std::string mime_type(std::string_view path) {
  static const std::pair<std::string_view, std::string_view> table[] = {
      {".html", "text/html"}, {".htm", "text/html"},         {".txt", "text/plain"}, {".css", "text/css"},
      {".js", "text/javascript"}, {".json", "application/json"}, {".png", "image/png"},  {".jpg", "image/jpeg"},
  };
  for (auto [ext, type] : table)
    if (ends_with(path, ext)) return std::string(type);
  return "application/octet-stream";
}

// URL の中に置けるように、英数字と "-._~" 以外を %xx にする（一覧の href に使う）
//   例: "a b<.txt" → "a%20b%3C.txt"
std::string percent_encode(std::string_view s) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

Response text_response(int status, std::string body, std::string type = "text/plain") {
  Response r;
  r.status = status;
  r.headers.emplace_back("Content-Type", std::move(type));
  r.body = std::move(body);
  return r;
}

Response redirect(int status, std::string location) {
  Response r = text_response(status, "");
  r.headers.emplace_back("Location", std::move(location));
  return r;
}

// errno から応答の状態（ないもの → 404、読めない → 403、そのほか → 500）
int status_from_errno(int err) {
  if (err == ENOENT || err == ENOTDIR) return 404;
  if (err == EACCES || err == EPERM) return 403;
  return 500;
}

// ファイルを開いて、本文として持たせる（読むのは server.cpp が、送りながら少しずつ）
Response file_response(const cfg::Server& server, const std::string& file, const struct stat& st) {
  int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return error_response(server, status_from_errno(errno));
  Response r;
  r.headers.emplace_back("Content-Type", mime_type(file));
  r.file = UniqueFd(fd);
  r.file_size = static_cast<std::size_t>(st.st_size);
  return r;
}

// ディレクトリの一覧（autoindex）。名前は HTML の特別な文字を逃がす（"<script>" という名前のファイルを置かれても、
// 一覧を見た人のブラウザでスクリプトとして動かないように）
//   例: ディレクトリ "/files/" に "a.txt" と "sub/" → <a href="a.txt">a.txt</a> と <a href="sub/">sub/</a>
Response directory_listing(const cfg::Server& server, const std::string& dir, const std::string& url_path) {
  DIR* d = ::opendir(dir.c_str());
  if (d == nullptr) return error_response(server, status_from_errno(errno));
  std::vector<std::string> names;
  while (struct dirent* e = ::readdir(d)) {
    std::string name = e->d_name;
    if (name == ".") continue;
    struct stat st{};
    if (::stat((dir + "/" + name).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) name += '/';
    names.push_back(std::move(name));
  }
  ::closedir(d);
  std::sort(names.begin(), names.end());  // readdir の順は決まっていない【仕様】。人が読むので並べる
  std::string body = "<html><head><title>Index of " + html_escape(url_path) + "</title></head><body>\n<h1>Index of " +
                     html_escape(url_path) + "</h1>\n<ul>\n";
  for (const std::string& name : names) {
    bool is_dir = name.back() == '/';
    std::string href = percent_encode(is_dir ? name.substr(0, name.size() - 1) : name) + (is_dir ? "/" : "");
    body += "<li><a href=\"" + href + "\">" + html_escape(name) + "</a></li>\n";
  }
  body += "</ul>\n</body></html>\n";
  return text_response(200, std::move(body), "text/html");
}

Response handle_get(const cfg::Server& server, const cfg::Location& loc, const std::string& file,
                    std::string_view raw_path, const std::string& url_path) {
  struct stat st{};
  if (::stat(file.c_str(), &st) != 0) return error_response(server, status_from_errno(errno));
  if (S_ISREG(st.st_mode)) return file_response(server, file, st);
  if (!S_ISDIR(st.st_mode)) return error_response(server, 403);
  // ディレクトリで末尾に "/" がない → "/" を付けた URL へ転送する（一覧の中の相対のリンクが、正しい場所を指すように）
  //   例: "/files" → 301 Location: "/files/"
  if (url_path.back() != '/') return redirect(301, std::string(raw_path) + "/");
  if (!loc.index.empty()) {
    std::string index_file = file + "/" + loc.index;
    struct stat ist{};
    if (::stat(index_file.c_str(), &ist) == 0 && S_ISREG(ist.st_mode)) return file_response(server, index_file, ist);
  }
  if (loc.autoindex) return directory_listing(server, file, url_path);
  return error_response(server, 403);
}

// POST の本文を upload_store/<パスの最後の区切り> に書く
//   例: POST /upload/note.txt、upload_store "site/uploads" → "site/uploads/note.txt" に書き、201 Location: /upload/note.txt
Response handle_upload(const cfg::Server& server, const cfg::Location& loc, const std::string& url_path,
                       const http::Request& request) {
  std::string name = url_path.substr(url_path.rfind('/') + 1);
  if (name.empty() || name == ".") return error_response(server, 400);
  std::string dest = loc.upload_store + "/" + name;
  int fd = ::open(dest.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0) return error_response(server, status_from_errno(errno));
  UniqueFd guard(fd);
  // 普通のファイルへの write は、その場で行う（epoll で見張れない。docs 5 節）
  std::size_t off = 0;
  while (off < request.body.size()) {
    ssize_t n = ::write(fd, request.body.data() + off, request.body.size() - off);
    if (n < 0) {
      if (errno == EINTR) continue;
      return error_response(server, 500);
    }
    off += static_cast<std::size_t>(n);
  }
  Response r = text_response(201, "created\n");
  r.headers.emplace_back("Location", url_path);
  return r;
}

Response handle_delete(const cfg::Server& server, const std::string& file) {
  struct stat st{};
  // lstat: シンボリックリンクなら、リンクそのものを見る（リンク先を消すわけではないので）
  if (::lstat(file.c_str(), &st) != 0) return error_response(server, status_from_errno(errno));
  if (S_ISDIR(st.st_mode)) return error_response(server, 403);
  if (::unlink(file.c_str()) != 0) return error_response(server, status_from_errno(errno));
  Response r;
  r.status = 204;
  return r;
}

}  // namespace

// 例: location "/upload"（root "site/uploads"、methods GET POST DELETE）、要求 "DELETE /upload/a.txt"
//   path "/upload/a.txt" → 接頭辞を除いた残り "/a.txt" → ファイル "site/uploads/a.txt" → 消して 204
Action handle_request(const cfg::Server& server, const http::Request& request) {
  Action action;
  std::string path, query;
  if (!http::split_target(request.target, path, query)) {
    action.response = error_response(server, 400);
    return action;
  }
  const std::string& m = request.method;
  if (m != "GET" && m != "POST" && m != "DELETE") {
    action.response = error_response(server, 501);
    return action;
  }
  const cfg::Location* loc = cfg::match_location(server, path);
  if (loc == nullptr) {
    action.response = error_response(server, 404);
    return action;
  }
  if (loc->redirect_status != 0) {
    action.response = redirect(loc->redirect_status, loc->redirect_url);
    return action;
  }
  if (!loc->allows(m)) {
    // 405 には、許すメソッドを Allow で付けなければならない（RFC 9110 15.5.6）
    action.response = error_response(server, 405);
    std::string allow;
    for (const std::string& method : loc->methods) allow += (allow.empty() ? "" : ", ") + method;
    action.response.headers.emplace_back("Allow", allow);
    return action;
  }
  if (loc->root.empty()) {
    action.response = error_response(server, 404);
    return action;
  }
  // 接頭辞 "/" はそのまま、ほかは接頭辞を除いた残り（"" か "/..."）を root に付ける
  std::string rest = loc->prefix == "/" ? path : path.substr(loc->prefix.size());
  std::string file = loc->root + rest;
  std::string_view raw_path = std::string_view(request.target).substr(0, request.target.find('?'));

  if (!loc->cgi_ext.empty() && ends_with(file, loc->cgi_ext) && m != "DELETE") {
    struct stat st{};
    if (::stat(file.c_str(), &st) != 0) {
      action.response = error_response(server, status_from_errno(errno));
      return action;
    }
    if (!S_ISREG(st.st_mode)) {
      action.response = error_response(server, 403);
      return action;
    }
    action.kind = Action::Kind::Cgi;
    action.cgi = CgiRequest{loc->cgi_interpreter, file, path, query};
    return action;
  }
  if (m == "GET") {
    action.response = handle_get(server, *loc, file, raw_path, path);
  } else if (m == "POST") {
    action.response = loc->upload_store.empty() ? error_response(server, 403) : handle_upload(server, *loc, path, request);
  } else {
    action.response = handle_delete(server, file);
  }
  return action;
}

Response error_response(const cfg::Server& server, int status) {
  auto it = server.error_pages.find(status);
  if (it != server.error_pages.end()) {
    // error_page のファイルは小さい前提で、全部を読む。読めなければ、既定の HTML にする
    int fd = ::open(it->second.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
      UniqueFd guard(fd);
      std::string body;
      char buf[4096];
      ssize_t n;
      while ((n = ::read(fd, buf, sizeof buf)) > 0) body.append(buf, static_cast<std::size_t>(n));
      if (n == 0) return text_response(status, std::move(body), "text/html");
    }
  }
  std::string line = std::to_string(status) + " " + reason_phrase(status);
  return text_response(status, "<html><body><h1>" + line + "</h1></body></html>\n", "text/html");
}

// 例: 状態 200、Content-Type text/html、本文 5 バイト、close false →
//   "HTTP/1.1 200 OK\r\nServer: webserv\r\nContent-Type: text/html\r\nContent-Length: 5\r\n\r\n"
std::string serialize_head(const Response& response, bool close) {
  std::string head = "HTTP/1.1 " + std::to_string(response.status) + " " + reason_phrase(response.status) + "\r\n";
  head += "Server: webserv\r\n";
  for (const auto& [name, value] : response.headers) head += name + ": " + value + "\r\n";
  // 204 には Content-Length を付けてはいけない（RFC 9110 8.6）。本文もない
  if (response.status != 204) head += "Content-Length: " + std::to_string(response.content_length()) + "\r\n";
  if (close) head += "Connection: close\r\n";
  head += "\r\n";
  return head;
}

const char* reason_phrase(int status) {
  switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 303: return "See Other";
    case 307: return "Temporary Redirect";
    case 308: return "Permanent Redirect";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 413: return "Content Too Large";
    case 414: return "URI Too Long";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 502: return "Bad Gateway";
    case 504: return "Gateway Timeout";
    case 505: return "HTTP Version Not Supported";
    default: return "Unknown";
  }
}

std::string html_escape(std::string_view s) {
  std::string out;
  for (char c : s) {
    switch (c) {
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '&': out += "&amp;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

// 例: "Status: 404 Not Found\nContent-Type: text/plain\n\nnope" → 404、Content-Type text/plain、本文 "nope"
//     "Location: /x\n\n" → 302（Status がなく Location だけ。RFC 3875 6.2.3 の転送）
//     "hello"（空行がない）→ 502
Response parse_cgi_output(std::string_view output) {
  // ヘッダの終わり: "\r\n\r\n" か "\n\n" の、先に来る方
  std::size_t crlf = output.find("\r\n\r\n"), lf = output.find("\n\n");
  std::size_t end, skip;
  if (crlf != std::string_view::npos && (lf == std::string_view::npos || crlf < lf)) {
    end = crlf;
    skip = 4;
  } else if (lf != std::string_view::npos) {
    end = lf;
    skip = 2;
  } else {
    Response bad;
    bad.status = 502;
    return bad;
  }
  Response r;
  bool has_status = false, has_location = false;
  std::string_view head = output.substr(0, end);
  while (!head.empty()) {
    std::size_t nl = head.find('\n');
    std::string_view line = head.substr(0, nl);
    head = nl == std::string_view::npos ? std::string_view{} : head.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    std::size_t colon = line.find(':');
    if (colon == std::string_view::npos || colon == 0) {
      r.status = 502;
      return r;
    }
    std::string name(line.substr(0, colon));
    std::string_view value = line.substr(colon + 1);
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
    std::string lower = name;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lower == "status") {
      // "404 Not Found" の先頭の 3 桁
      if (value.size() < 3 || !std::all_of(value.begin(), value.begin() + 3, [](char c) { return c >= '0' && c <= '9'; })) {
        r.status = 502;
        return r;
      }
      r.status = std::atoi(std::string(value.substr(0, 3)).c_str());
      if (r.status < 100 || r.status > 599) {
        r.status = 502;
        return r;
      }
      has_status = true;
    } else if (lower == "content-length" || lower == "connection" || lower == "transfer-encoding") {
      // 長さと接続は、このサーバーが決める（子の申告と実際の長さが違うと、接続の区切りが壊れる）
    } else {
      if (lower == "location") has_location = true;
      r.headers.emplace_back(std::move(name), std::string(value));
    }
  }
  if (!has_status && has_location) r.status = 302;
  r.body = std::string(output.substr(end + skip));
  return r;
}

// 例: GET /cgi-bin/echo.py?x=1、Host a.test、ポート 8080、相手 127.0.0.1 →
//   REQUEST_METHOD=GET QUERY_STRING=x=1 SCRIPT_NAME=/cgi-bin/echo.py SERVER_PORT=8080 HTTP_HOST=a.test …
std::vector<std::string> cgi_environment(const http::Request& request, const CgiRequest& cgi,
                                         const std::string& server_name, unsigned port, const std::string& remote_addr) {
  std::vector<std::string> env;
  char abs[PATH_MAX];
  std::string filename = ::realpath(cgi.script_path.c_str(), abs) ? std::string(abs) : cgi.script_path;
  env.push_back("GATEWAY_INTERFACE=CGI/1.1");
  env.push_back("REQUEST_METHOD=" + request.method);
  env.push_back("QUERY_STRING=" + cgi.query);
  env.push_back("SCRIPT_NAME=" + cgi.script_name);
  env.push_back("SCRIPT_FILENAME=" + filename);
  env.push_back("PATH_INFO=");
  env.push_back("SERVER_PROTOCOL=HTTP/1." + std::to_string(request.minor_version));
  env.push_back("SERVER_NAME=" + server_name);
  env.push_back("SERVER_PORT=" + std::to_string(port));
  env.push_back("REMOTE_ADDR=" + remote_addr);
  // 本文があるときだけ（RFC 3875 4.1.2: 本文がなければ CONTENT_LENGTH を付けない）
  if (!request.body.empty()) env.push_back("CONTENT_LENGTH=" + std::to_string(request.body.size()));
  if (const std::string* type = request.header("content-type")) env.push_back("CONTENT_TYPE=" + *type);
  // そのほかのヘッダは HTTP_<大文字、"-" を "_" に>（例: "user-agent" → HTTP_USER_AGENT）。
  // Content-Length・Content-Type は上で渡したので外す。Proxy は外す（HTTP_PROXY を、子の HTTP の取得の
  // 設定と取り違える事故がある。httpoxy の脆弱性）
  for (const auto& [name, value] : request.headers) {
    if (name == "content-length" || name == "content-type" || name == "proxy") continue;
    std::string key = "HTTP_";
    for (char c : name) key += c == '-' ? '_' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    env.push_back(key + "=" + value);
  }
  return env;
}

}  // namespace web
