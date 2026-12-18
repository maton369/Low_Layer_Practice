// 読む順番 7/7（の前半。後半は src/server.cpp）
//   前に読む: src/handler.cpp
//   次に読む: src/server.cpp
//   このファイルが使う: include/config.hpp、include/handler.hpp、p26 の event_loop.h
//   このファイルを使う: src/server.cpp、src/main.cpp
//
// サーバー: listen のソケット、接続、CGI の子を持ち、p26 のイベントループ（1 つのスレッド、1 つの epoll）で回す。
//
//   持つもの（所有権）
//   Server
//   ├─ listeners_   ポートごとの listen のソケット
//   ├─ conns_       fd → Connection（unique_ptr。閉じるときに表から消すと、オブジェクトも消える）
//   ├─ cgis_        pid → Cgi（unique_ptr。子を回収するまで残す。接続が先に消えても、回収は SIGCHLD で行う）
//   └─ loop_、signal_fd_
//
//   Connection と Cgi は、互いをポインタで指す（持ち主ではない）。片方を消すときは、もう片方のポインタを nullptr にする。
#ifndef WEBSERV_SERVER_HPP
#define WEBSERV_SERVER_HPP

#include <sys/types.h>

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "config.hpp"
#include "handler.hpp"

struct loop;

namespace web {

class Server {
 public:
  explicit Server(cfg::Config config);
  ~Server();
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  // listen のソケットと signalfd を作り、ポートごとに "listening <port>" を書く。失敗で false（理由は標準エラー）
  bool start();
  // SIGTERM・SIGINT まで回す。0 で正常
  int run();

 private:
  struct Listener;
  struct Connection;
  struct Cgi;
  enum class Flush { Done, Blocked, Error };

  // p26 のループは C の関数ポインタで呼ぶので、static の関数で受けて、arg からオブジェクトに戻る
  static void on_listen(struct loop* loop, int fd, unsigned events, void* arg);
  static void on_resume_accept(struct loop* loop, void* arg);
  static void on_client(struct loop* loop, int fd, unsigned events, void* arg);
  static void on_conn_timer(struct loop* loop, void* arg);
  static void on_cgi_io(struct loop* loop, int fd, unsigned events, void* arg);
  static void on_cgi_timer(struct loop* loop, void* arg);
  static void on_signal(struct loop* loop, int fd, unsigned events, void* arg);

  void accept_all(Listener& listener);
  bool read_input(Connection& c);
  bool advance(Connection& c);
  void start_next_request(Connection& c);
  void dispatch(Connection& c);
  void queue_response(Connection& c, Response response, bool close);
  Flush flush(Connection& c);
  bool fill_from_file(Connection& c);
  void update_watch(Connection& c);
  void set_deadline(Connection& c);
  void close_conn(Connection& c);

  void start_cgi(Connection& c, const cfg::Server& server, const CgiRequest& request);
  void cgi_write(Cgi& cgi);
  void cgi_read(Cgi& cgi);
  void maybe_finish_cgi(Cgi& cgi);
  void detach_cgi(Cgi& cgi);
  void reap_children();

  cfg::Config config_;
  struct loop* loop_ = nullptr;
  int signal_fd_ = -1;
  std::vector<std::unique_ptr<Listener>> listeners_;
  std::unordered_map<int, std::unique_ptr<Connection>> conns_;
  std::unordered_map<pid_t, std::unique_ptr<Cgi>> cgis_;
};

}  // namespace web

#endif
