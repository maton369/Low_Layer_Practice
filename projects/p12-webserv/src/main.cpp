// 読む順番: 最後（src/server.cpp の後）
//   このファイルが使う: include/config.hpp（parse_config）、include/server.hpp
//   このファイルを使う: なし（プログラムの入口）
//
// webserv <設定ファイル>
//   設定を読み（誤りなら "config: line N: 理由" を書いて 1）、サーバーを起動して、SIGTERM・SIGINT まで回す。
#include <csignal>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

#include "config.hpp"
#include "server.hpp"

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "usage: webserv <config>\n";
    return 2;
  }
  std::ifstream file(argv[1]);
  if (!file) {
    std::cerr << "cannot open " << argv[1] << "\n";
    return 1;
  }
  std::stringstream text;
  text << file.rdbuf();
  // ファイルの場所は、設定ファイルのディレクトリから見た相対の場所（例: "tests/site/test.conf" → "tests/site/"）
  std::string path = argv[1];
  std::string base_dir = path.find('/') == std::string::npos ? "" : path.substr(0, path.rfind('/') + 1);
  cfg::Config config;
  try {
    config = cfg::parse_config(text.str(), base_dir);
  } catch (const cfg::ConfigError& e) {
    std::cerr << e.what() << "\n";
    return 1;
  }
  // CGI の pipe に書くとき、子が先に終わっていると SIGPIPE で、このプロセスが終わってしまう。無視して EPIPE で受ける
  // （ソケットは send の MSG_NOSIGNAL で防いでいるが、pipe の write には同じ印がない）
  std::signal(SIGPIPE, SIG_IGN);
  web::Server server(std::move(config));
  if (!server.start()) return 1;
  return server.run();
}
