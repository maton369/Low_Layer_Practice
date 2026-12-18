// 読む順番 3/7
//   前に読む: src/http_parser.cpp
//   次に読む: src/config.cpp
//   このファイルが使う: なし（標準ライブラリだけ）
//   このファイルを使う: src/config.cpp、src/handler.cpp、src/server.cpp、src/main.cpp、tests/test_units.cpp
//
// 設定ファイルの約束（この課題の仕様。変更しない）。書き方は SUBJECT.md の「設定ファイル」。
//
//   Config
//   ├─ timeout_ms
//   └─ servers[]          ← ファイルに書いた順
//      ├─ port、server_name、client_max_body_size、error_pages{状態 → ファイル}
//      └─ locations[]     ← ファイルに書いた順（一致は match_location で一番長い接頭辞を選ぶ）
//         └─ prefix、methods、root、index、autoindex、upload_store、cgi_ext・cgi_interpreter、redirect
//
// ファイルの場所は、読み込みのときに設定ファイルのディレクトリを前に付けて、そのまま使える形にしておく。
#ifndef WEBSERV_CONFIG_HPP
#define WEBSERV_CONFIG_HPP

#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace cfg {

struct Location {
  std::string prefix;                        // "/upload"（末尾の "/" は取り除く。"/" だけはそのまま）
  std::vector<std::string> methods{"GET"};  // 許すメソッド
  std::string root;                          // 空なら、ファイルを返さない（return だけの location など）
  std::string index;
  bool autoindex = false;
  std::string upload_store;
  std::string cgi_ext;          // ".py"
  std::string cgi_interpreter;  // "/usr/bin/python3"
  int redirect_status = 0;      // 0 なら転送しない
  std::string redirect_url;

  bool allows(std::string_view method) const;
};

struct Server {
  std::uint16_t port = 0;
  std::string server_name;
  std::size_t client_max_body_size = 1024 * 1024;
  std::map<int, std::string> error_pages;
  std::vector<Location> locations;
};

struct Config {
  long timeout_ms = 10000;
  std::vector<Server> servers;
};

// 設定の誤り。what() は "config: line 3: unknown directive 'foo'" の形
struct ConfigError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// text を読む。base_dir は、ファイルの場所の前に付けるディレクトリ（"conf/" など。空なら付けない）。
// 誤りなら ConfigError を投げる。
Config parse_config(std::string_view text, const std::string& base_dir);

// path（%xx を戻した後）に一致する location のうち、接頭辞が一番長いもの。なければ nullptr。
//   例: 接頭辞 "/" と "/upload"。"/upload/a.txt" → "/upload"、"/uploads" → "/"
const Location* match_location(const Server& server, std::string_view path);

// ポート port で待つ server のうち、host（":ポート" を除いたもの）と server_name が一致するもの。
// なければ、そのポートの最初の server。
const Server& select_server(const Config& config, std::uint16_t port, std::string_view host);

}  // namespace cfg

#endif
