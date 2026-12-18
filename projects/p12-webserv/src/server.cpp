// 読む順番 7/7（の後半）
//   前に読む: include/server.hpp
//   次に読む: src/main.cpp、tests/clients.py
//   このファイルが使う: include/server.hpp、p26 の event_loop.h、accept4・recv・send・pipe2・fork・execve・signalfd・waitpid
//   このファイルを使う: src/main.cpp
//
// 接続 1 つの一生（Connection の busy・cgi で表す）:
//
//   ┌──> 要求を待つ（busy false）── 読める → in に足す → 解析器に渡す ─┬─ 足りない → 待つ
//   │      期限: 待ち始めから timeout_ms（届いたバイトでは延ばさない）    ├─ 誤り → 誤りの応答（閉じる印）
//   │      期限切れ: 途中まで届いていれば 408、何もなければ黙って閉じる    └─ 1 つ完成 → dispatch
//   │                                                                        ├─ 応答が決まった → 送る
//   │                                                                        └─ CGI → 子を待つ（cgi が非 null）
//   │    応答を送る（busy true）── 書ける → send ─ 送り残し → 書けるのを待つ
//   │      期限: 送れるたびに延ばす（遅くても受け取り続ける相手は切らない）
//   └──── 送り終えた ── 閉じる印があれば閉じる。なければ次の要求へ（in に残りがあれば、すぐ解析する: パイプライン）
//
// 見張る events: 要求を待つ間だけ読む。応答を送る間（と CGI を待つ間）は読まない（次の要求は、今の応答を
// 送り終えてから。読まなければ、相手の送信はカーネルの受信のバッファで止まる: TCP の背圧。p26 の 4 節）。
// 書きは、送り残しがあるときだけ見張る（いつも見張ると、書ける間ずっと起こされる。p26）。
#include "server.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>

extern "C" {
#include "event_loop.h"
}

namespace web {

namespace {
constexpr std::size_t kReadBudget = 64 * 1024;          // 1 回の知らせで 1 つの接続から読む上限（ほかの接続を待たせない）
constexpr std::size_t kFileChunk = 64 * 1024;           // ファイルを 1 回に読む量（送り残しがこれ未満のときに足す）
constexpr std::size_t kMaxCgiOutput = 16 * 1024 * 1024;  // CGI の出力の上限（超えたら子を止めて 502）
constexpr long kAcceptPauseMs = 100;                    // fd が尽きたとき、accept を休む時間
}  // namespace

struct Server::Listener {
  Server* owner;
  int fd;
  std::uint16_t port;
};

struct Server::Connection {
  Server* owner;
  int fd;
  std::uint16_t port;
  std::string remote_addr;
  http::RequestParser parser;
  std::string in;              // 受け取ったが、まだ解析器が食べていないバイト（パイプラインの次の要求）
  std::string out;             // 送る待ちのバイト（応答の頭、本文、ファイルから読んだ分）
  std::size_t out_off = 0;     // out のうち、送り終えたところ
  UniqueFd file;               // 送っている途中のファイル
  std::size_t file_left = 0;   // ファイルのうち、まだ out に読んでいないバイト
  bool busy = false;           // 要求を 1 つ処理中（応答を送っている、または CGI を待っている）
  bool close_after = false;    // 今の応答を送り終えたら閉じる
  bool peer_eof = false;       // 相手が送り終えた（recv が 0）
  long timer = 0;              // 期限のタイマー（0 ならない）
  std::int64_t deadline = 0;   // 期限の時刻（loop_now の ms）
  Cgi* cgi = nullptr;          // 待っている CGI（持ち主は Server::cgis_）

  Connection(Server* s, int f, std::uint16_t p, std::string addr)
      : owner(s),
        fd(f),
        port(p),
        remote_addr(std::move(addr)),
        // 本文の上限は、Host で server を選んでから決まる。ヘッダを読み終えたときに解析器から呼ばれる
        parser([s, p](const http::Request& r) {
          const std::string* host = r.header("host");
          return cfg::select_server(s->config_, p, host ? *host : "").client_max_body_size;
        }) {}
};

struct Server::Cgi {
  Server* owner;
  pid_t pid;
  Connection* conn;      // 応答を待っている接続。期限切れなどで切り離したら nullptr
  UniqueFd in;           // 子の標準入力へ書く側
  UniqueFd out;          // 子の標準出力を読む側
  std::string input;     // 子に渡す本文
  std::size_t input_off = 0;
  std::string output;    // 子から読んだもの
  bool out_eof = false;  // 子の標準出力が閉じた
  bool exited = false;   // waitpid で回収した
  int wait_status = 0;
  long timer = 0;
};

Server::Server(cfg::Config config) : config_(std::move(config)) {}

Server::~Server() {
  // 片付け: 接続を閉じ、まだ動いている CGI の子を止めて回収し、ループを消す（ASan のリーク検出で取りこぼしを見る）
  while (!conns_.empty()) close_conn(*conns_.begin()->second);
  for (auto& [pid, cgi] : cgis_) {
    if (!cgi->exited) {
      ::kill(pid, SIGKILL);
      // SIGKILL の後の waitpid は、すぐ戻る（子は止められない）。終わるときだけなので、ここでは待ってよい
      ::waitpid(pid, nullptr, 0);
    }
    if (cgi->in) loop_unwatch(loop_, cgi->in.get());
    if (cgi->out) loop_unwatch(loop_, cgi->out.get());
  }
  cgis_.clear();
  for (auto& l : listeners_) {
    if (loop_) loop_unwatch(loop_, l->fd);
    ::close(l->fd);
  }
  if (signal_fd_ >= 0) {
    if (loop_) loop_unwatch(loop_, signal_fd_);
    ::close(signal_fd_);
  }
  if (loop_) loop_destroy(loop_);
}

bool Server::start() {
  loop_ = loop_create();
  if (loop_ == nullptr) return std::perror("loop_create"), false;
  // 1. ポートごとに 1 つの listen のソケット（同じポートの server は、1 つのソケットを共有し、Host で選び分ける）
  for (const cfg::Server& s : config_.servers) {
    bool seen = false;
    for (auto& l : listeners_) seen = seen || l->port == s.port;
    if (seen) continue;
    int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return std::perror("socket"), false;
    int one = 1;
    // SO_REUSEADDR: 前の実行の接続が TIME_WAIT に残っていても、同じ番号で listen できる
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(s.port);
    // 127.0.0.1 だけで待つ（学習用のサーバーを、ほかの機械から届かせない）
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || ::listen(fd, 4096) != 0) {
      std::fprintf(stderr, "listen %u: %s\n", s.port, std::strerror(errno));
      ::close(fd);
      return false;
    }
    listeners_.push_back(std::make_unique<Listener>(Listener{this, fd, s.port}));
    loop_watch(loop_, fd, LOOP_READ, on_listen, listeners_.back().get());
  }
  // 2. SIGTERM・SIGINT・SIGCHLD を、ハンドラでなく fd から読む（signalfd。p26・p23）。
  //    止めておいたシグナルは、子に引き継がれる。子では exec の前に止めを外す（start_cgi）
  sigset_t mask;
  sigemptyset(&mask);
  sigaddset(&mask, SIGTERM);
  sigaddset(&mask, SIGINT);
  sigaddset(&mask, SIGCHLD);
  sigprocmask(SIG_BLOCK, &mask, nullptr);
  signal_fd_ = ::signalfd(-1, &mask, SFD_NONBLOCK | SFD_CLOEXEC);
  if (signal_fd_ < 0) return std::perror("signalfd"), false;
  loop_watch(loop_, signal_fd_, LOOP_READ, on_signal, this);
  for (auto& l : listeners_) std::printf("listening %u\n", l->port);
  std::fflush(stdout);
  return true;
}

int Server::run() { return loop_run(loop_) == 0 ? 0 : 1; }

// ---------------------------------------------------------------- 接続を受ける

void Server::on_listen(struct loop*, int, unsigned, void* arg) {
  auto* l = static_cast<Listener*>(arg);
  l->owner->accept_all(*l);
}

void Server::on_resume_accept(struct loop* loop, void* arg) {
  auto* l = static_cast<Listener*>(arg);
  loop_watch(loop, l->fd, LOOP_READ, on_listen, l);
}

// 待っている接続を、EAGAIN（もうない）まで受ける。
void Server::accept_all(Listener& l) {
  for (;;) {
    sockaddr_in addr{};
    socklen_t len = sizeof addr;
    int fd = ::accept4(l.fd, reinterpret_cast<sockaddr*>(&addr), &len, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0) {
      if (errno == EINTR || errno == ECONNABORTED) continue;
      if (errno == EMFILE || errno == ENFILE) {
        // fd が尽きた: 待っている接続は残ったまま。レベルトリガなので、見張り続けると毎周起こされて CPU を回す。
        // 少し休んでから見張り直す（libuv の uv__emfile_trick は、予備の fd を閉じて受けてすぐ閉じる別の手を使う）
        loop_watch(loop_, l.fd, 0, on_listen, &l);
        loop_add_timer(loop_, kAcceptPauseMs, on_resume_accept, &l);
      }
      return;  // EAGAIN: もうない
    }
    char ip[INET_ADDRSTRLEN] = "";
    ::inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof ip);
    auto conn = std::make_unique<Connection>(this, fd, l.port, ip);
    Connection& c = *conn;
    conns_.emplace(fd, std::move(conn));
    set_deadline(c);
    update_watch(c);
  }
}

// ---------------------------------------------------------------- 接続の読み書き

void Server::on_client(struct loop*, int, unsigned events, void* arg) {
  auto* c = static_cast<Connection*>(arg);
  Server* s = c->owner;
  if ((events & LOOP_READ) && !s->read_input(*c)) return;  // false: 閉じた（c はもうない）
  s->advance(*c);
}

// 読めるだけ読む（上限 kReadBudget）。接続を閉じたら false。
//   例: 相手が "GET / HTTP/1.1\r\nHost: a\r\n\r\n"（27 バイト）を送った
//   回 | recv の結果       | in の長さ
//   1  | 27                | 27
//   2  | −1（EAGAIN）      | 27 → 抜ける
bool Server::read_input(Connection& c) {
  char buf[16 * 1024];
  std::size_t total = 0;
  while (total < kReadBudget) {
    ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
    if (n > 0) {
      c.in.append(buf, static_cast<std::size_t>(n));
      total += static_cast<std::size_t>(n);
      continue;
    }
    if (n == 0) {
      c.peer_eof = true;  // 相手が送り終えた。in に残った要求には、まだ応答する
      break;
    }
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
    close_conn(c);  // ECONNRESET など
    return false;
  }
  return true;
}

// 進められるところまで進める（要求を読み、応答を送り、送り終えたら次の要求へ）。接続を閉じたら false。
//
// 例: in に要求 2 つ（パイプライン）、どちらも小さいファイルの GET
//   周 | busy  | すること                                     | 結果
//   1  | false | 1 つ目を解析 → 完成 → 応答を out に置く      | busy true
//   1  | true  | flush → 全部送れた → 次へ                    | busy false、parser を reset
//   2  | false | 2 つ目を解析 → 完成 → 応答を out に置く      | busy true
//   2  | true  | flush → 全部送れた → 次へ                    | busy false
//   3  | false | in が空 → 抜ける。読みを見張る
bool Server::advance(Connection& c) {
  for (;;) {
    if (!c.busy && !c.in.empty()) start_next_request(c);
    if (!c.busy) break;        // 要求の続きを待つ
    if (c.cgi != nullptr) break;  // CGI の子を待つ（終わったら maybe_finish_cgi が、もう一度 advance を呼ぶ）
    Flush r = flush(c);
    if (r == Flush::Error) {
      close_conn(c);
      return false;
    }
    if (r == Flush::Blocked) break;  // 送信のバッファが一杯。書けるのを待つ
    // 1 つの応答を送り終えた
    if (c.close_after) {
      close_conn(c);
      return false;
    }
    c.busy = false;
    c.parser.reset();
    set_deadline(c);  // 次の要求を待つ期限を、今から数え直す
  }
  // 相手が送り終えていて、処理中の要求もない → これ以上の要求は来ない
  if (!c.busy && c.peer_eof) {
    close_conn(c);
    return false;
  }
  update_watch(c);
  return true;
}

// in を解析器に渡す。1 つ完成したら dispatch、誤りなら誤りの応答を置く（どちらも busy になる）。
void Server::start_next_request(Connection& c) {
  std::size_t consumed = 0;
  http::RequestParser::Result r = c.parser.feed(c.in, consumed);
  c.in.erase(0, consumed);
  if (r == http::RequestParser::Result::NeedMore) return;
  c.busy = true;
  if (r == http::RequestParser::Result::Complete) {
    dispatch(c);
    return;
  }
  // 誤り: 要求の区切りが分からなくなったので、残りは捨て、応答の後で閉じる
  c.in.clear();
  const std::string* host = c.parser.request().header("host");
  queue_response(c, error_response(cfg::select_server(config_, c.port, host ? *host : ""), c.parser.error_status()), true);
}

void Server::dispatch(Connection& c) {
  const http::Request& req = c.parser.request();
  const std::string* host = req.header("host");
  const cfg::Server& server = cfg::select_server(config_, c.port, host ? *host : "");
  Action action = handle_request(server, req);
  if (action.kind == Action::Kind::Cgi) {
    start_cgi(c, server, action.cgi);
    return;
  }
  queue_response(c, std::move(action.response), !req.keep_alive());
}

// 応答を out に置く（本文がファイルなら、少しずつ足すために持っておく）。送るのは flush。
void Server::queue_response(Connection& c, Response response, bool close) {
  c.close_after = c.close_after || close;
  c.out = serialize_head(response, c.close_after);
  c.out_off = 0;
  if (response.file) {
    c.file = std::move(response.file);
    c.file_left = response.file_size;
  } else if (response.status != 204) {
    c.out += response.body;
  }
  set_deadline(c);  // 送る期限（送れるたびに延ばす。flush）
}

// 送れるだけ送る。全部送った → Done、送信のバッファが一杯 → Blocked、相手が壊れた → Error
//
// 例: 8 MiB のファイル、相手の受け取りが遅い
//   周 | out の残り          | すること                                           | 結果
//   1  | 頭 120 B            | 残りが 64 KiB 未満 → ファイルから 64 KiB を足す    |
//   1  | 頭 + 64 KiB         | send 40 KiB → もう一度 send → EAGAIN               | Blocked（書けるのを待つ）
//   2  | 24 KiB（書けた後）  | 残りが 64 KiB 未満 → 送った分を捨て、64 KiB を足す |
// ファイルは、送れた分だけ読む。全部をメモリに読まないので、同時に送る相手が多くても、1 つの接続のメモリは
// 128 KiB 程度で済む（送る速さは、相手が受け取る速さで決まる: 背圧）。
// 頭とファイルの最初の分を、1 回の send にまとめる（別々に送ると、システムコールが 1 回増える。小さい送信が
// 2 つ続くと、Nagle のアルゴリズムが 2 つ目を、1 つ目の確認（遅延 ACK）が来るまで止めることもある。docs 6 節）
Server::Flush Server::flush(Connection& c) {
  bool progressed = false;
  for (;;) {
    if (c.file_left > 0 && c.out.size() - c.out_off < kFileChunk) {
      c.out.erase(0, c.out_off);  // 送り終えた分を捨てる（残りは 64 KiB 未満なので、写すのは安い）
      c.out_off = 0;
      if (!fill_from_file(c)) return Flush::Error;
    }
    if (c.out_off == c.out.size()) {
      c.out.clear();
      c.out_off = 0;
      return Flush::Done;
    }
    // MSG_NOSIGNAL: 相手が閉じたソケットに送っても SIGPIPE を出さず、EPIPE を返す
    ssize_t n = ::send(c.fd, c.out.data() + c.out_off, c.out.size() - c.out_off, MSG_NOSIGNAL);
    if (n > 0) {
      c.out_off += static_cast<std::size_t>(n);
      progressed = true;
      continue;
    }
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      if (progressed) c.deadline = loop_now() + config_.timeout_ms;  // 送れたので、期限を延ばす
      return Flush::Blocked;
    }
    return Flush::Error;
  }
}

// ファイルから、次の kFileChunk バイトを out の後ろに足す。普通のファイルの read は、その場で済む（ディスクを待つ間、
// ループ全体が止まる。ページキャッシュに載っていれば速い。docs 5 節）
bool Server::fill_from_file(Connection& c) {
  std::size_t want = std::min(c.file_left, kFileChunk);
  std::size_t old = c.out.size();
  c.out.resize(old + want);
  ssize_t n;
  do {
    n = ::read(c.file.get(), c.out.data() + old, want);
  } while (n < 0 && errno == EINTR);
  // 0 や失敗: 送っている途中でファイルが縮んだ。Content-Length を約束済みなので、接続を閉じるしかない
  if (n <= 0) return false;
  c.out.resize(old + static_cast<std::size_t>(n));
  c.file_left -= static_cast<std::size_t>(n);
  if (c.file_left == 0) c.file.reset();
  return true;
}

void Server::update_watch(Connection& c) {
  unsigned events = 0;
  if (!c.busy && !c.peer_eof) events |= LOOP_READ;
  if (c.busy && c.cgi == nullptr && c.out_off < c.out.size()) events |= LOOP_WRITE;
  loop_watch(loop_, c.fd, events, on_client, &c);
}

// 期限を今から timeout_ms にする。タイマーは 1 つの接続に 1 つだけ持ち、期限を延ばすときは deadline を書き換えるだけ
// （送るたびにタイマーを取り消して足し直すと、タイマーの表が忙しくなる。切れたときに deadline を見て、まだなら足し直す）
void Server::set_deadline(Connection& c) {
  c.deadline = loop_now() + config_.timeout_ms;
  if (c.timer == 0) c.timer = loop_add_timer(loop_, config_.timeout_ms, on_conn_timer, &c);
}

// 例: timeout 2000 ms。要求を待ち始めて 2000 ms。"GET / HT" までしか届いていない → 408 を送って閉じる
void Server::on_conn_timer(struct loop* loop, void* arg) {
  auto* c = static_cast<Connection*>(arg);
  Server* s = c->owner;
  c->timer = 0;
  if (c->cgi != nullptr) return;  // CGI を待つ間は、CGI のタイマーが見張る
  std::int64_t now = loop_now();
  if (now < c->deadline) {
    // 期限が延びていた（送れたので）。残りの時間で足し直す
    c->timer = loop_add_timer(loop, c->deadline - now, on_conn_timer, c);
    return;
  }
  if (c->busy) {
    s->close_conn(*c);  // 応答を受け取らない相手。送れないので閉じる
    return;
  }
  if (!c->parser.started()) {
    s->close_conn(*c);  // Keep-Alive で次の要求が来なかった。黙って閉じる
    return;
  }
  // 要求の途中で止まっている（slowloris 型）。408 を返して閉じる
  c->busy = true;
  c->in.clear();
  s->queue_response(*c, error_response(cfg::select_server(s->config_, c->port, ""), 408), true);
  s->advance(*c);
}

void Server::close_conn(Connection& c) {
  if (c.cgi != nullptr) {
    // 応答を待っている CGI がいる: 子を止め、接続から切り離す（回収は SIGCHLD で）
    ::kill(c.cgi->pid, SIGKILL);
    detach_cgi(*c.cgi);
  }
  if (c.timer != 0) loop_cancel_timer(loop_, c.timer);
  loop_unwatch(loop_, c.fd);
  ::close(c.fd);
  conns_.erase(c.fd);  // ここで Connection が消える。この後 c に触ってはいけない
}

// ---------------------------------------------------------------- CGI

// 子を起動する。
//
//   親（このサーバー）                         子（インタープリター）
//   in_pipe[1]  ── 本文 ──>  in_pipe[0]  = 標準入力（0）
//   out_pipe[0] <── 出力 ──  out_pipe[1] = 標準出力（1）
//
// 親は自分の側の 2 つをノンブロッキングにして、ループで見張る（子が遅くても、ほかの接続は止まらない）。
void Server::start_cgi(Connection& c, const cfg::Server& server, const CgiRequest& request) {
  const http::Request& req = c.parser.request();
  std::vector<std::string> env = cgi_environment(req, request, server.server_name.empty() ? "localhost" : server.server_name,
                                                 c.port, c.remote_addr);
  std::string dir = request.script_path.substr(0, request.script_path.rfind('/') + 1);
  std::string script = request.script_path.substr(request.script_path.rfind('/') + 1);
  if (dir.empty()) dir = ".";
  // exec に渡す配列は fork の前に作る（子では、なるべく何も確保しない）
  std::vector<char*> envp;
  for (std::string& e : env) envp.push_back(e.data());
  envp.push_back(nullptr);
  std::string interpreter = request.interpreter;
  char* argv[] = {interpreter.data(), script.data(), nullptr};

  int in_pipe[2], out_pipe[2];
  if (::pipe2(in_pipe, O_CLOEXEC) != 0) {
    queue_response(c, error_response(server, 500), !req.keep_alive());
    return;
  }
  if (::pipe2(out_pipe, O_CLOEXEC) != 0) {
    ::close(in_pipe[0]);
    ::close(in_pipe[1]);
    queue_response(c, error_response(server, 500), !req.keep_alive());
    return;
  }
  pid_t pid = ::fork();
  if (pid == 0) {
    // 子: シグナルの止めを外す（止めたまま exec すると、子は SIGTERM も受け取らない）。
    // 無視（SIG_IGN）の設定は exec の後も残るので、SIGPIPE を既定に戻す
    sigset_t empty;
    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK, &empty, nullptr);
    std::signal(SIGPIPE, SIG_DFL);
    // dup2 で作った 0・1 には CLOEXEC が付かない（exec の後も残る）。元の pipe の fd は CLOEXEC で閉じる
    if (::dup2(in_pipe[0], 0) < 0 || ::dup2(out_pipe[1], 1) < 0 || ::chdir(dir.c_str()) != 0) ::_exit(127);
    ::execve(interpreter.c_str(), argv, envp.data());
    ::_exit(127);  // exec の失敗。出力がないまま終わるので、親は 502 を返す
  }
  ::close(in_pipe[0]);
  ::close(out_pipe[1]);
  if (pid < 0) {
    ::close(in_pipe[1]);
    ::close(out_pipe[0]);
    queue_response(c, error_response(server, 500), !req.keep_alive());
    return;
  }
  ::fcntl(in_pipe[1], F_SETFL, O_NONBLOCK);
  ::fcntl(out_pipe[0], F_SETFL, O_NONBLOCK);
  auto owned = std::make_unique<Cgi>();
  Cgi& cgi = *owned;
  cgi.owner = this;
  cgi.pid = pid;
  cgi.conn = &c;
  cgi.in = UniqueFd(in_pipe[1]);
  cgi.out = UniqueFd(out_pipe[0]);
  cgi.input = std::move(c.parser.request().body);
  cgis_.emplace(pid, std::move(owned));
  c.cgi = &cgi;
  if (cgi.input.empty()) {
    cgi.in.reset();  // 本文がない: すぐ閉じる（子は標準入力で EOF を読む）
  } else {
    loop_watch(loop_, cgi.in.get(), LOOP_WRITE, on_cgi_io, &cgi);
  }
  loop_watch(loop_, cgi.out.get(), LOOP_READ, on_cgi_io, &cgi);
  cgi.timer = loop_add_timer(loop_, config_.timeout_ms, on_cgi_timer, &cgi);
  update_watch(c);  // CGI を待つ間、接続は何も見張らない
}

void Server::on_cgi_io(struct loop*, int fd, unsigned, void* arg) {
  auto* cgi = static_cast<Cgi*>(arg);
  Server* s = cgi->owner;
  if (cgi->in && fd == cgi->in.get()) s->cgi_write(*cgi);
  else if (cgi->out && fd == cgi->out.get()) s->cgi_read(*cgi);
  // maybe_finish_cgi は cgi を消すことがある。最後に 1 回だけ呼ぶ
  s->maybe_finish_cgi(*cgi);
}

void Server::cgi_write(Cgi& cgi) {
  while (cgi.input_off < cgi.input.size()) {
    ssize_t n = ::write(cgi.in.get(), cgi.input.data() + cgi.input_off, cgi.input.size() - cgi.input_off);
    if (n > 0) {
      cgi.input_off += static_cast<std::size_t>(n);
      continue;
    }
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;  // pipe が一杯。子が読むのを待つ
    break;  // EPIPE: 子が標準入力を読まずに閉じた。残りは捨てる（SIGPIPE は main で無視にしている）
  }
  loop_unwatch(loop_, cgi.in.get());
  cgi.in.reset();  // 書き終えた: 閉じて、子に EOF を知らせる
}

void Server::cgi_read(Cgi& cgi) {
  char buf[16 * 1024];
  for (;;) {
    ssize_t n = ::read(cgi.out.get(), buf, sizeof buf);
    if (n > 0) {
      cgi.output.append(buf, static_cast<std::size_t>(n));
      if (cgi.output.size() > kMaxCgiOutput) {
        ::kill(cgi.pid, SIGKILL);
        cgi.output.clear();  // 空の出力 → 502
        break;
      }
      continue;
    }
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
    break;  // 0: 子が標準出力を閉じた（終わった）
  }
  cgi.out_eof = true;
  loop_unwatch(loop_, cgi.out.get());
  cgi.out.reset();
}

// 出力を読み終え、子も回収できたら、応答を作る。
// （両方を待つ: 出力の終わりだけでは、子の終わり方（exit の値）が分からない）
void Server::maybe_finish_cgi(Cgi& cgi) {
  if (!cgi.out_eof || !cgi.exited) return;
  Connection* c = cgi.conn;
  if (c == nullptr) return;  // 切り離し済み（もう消されている）
  bool ok_exit = WIFEXITED(cgi.wait_status) && WEXITSTATUS(cgi.wait_status) == 0;
  const http::Request& req = c->parser.request();
  const std::string* host = req.header("host");
  const cfg::Server& server = cfg::select_server(config_, c->port, host ? *host : "");
  Response response;
  if (cgi.output.empty() && !ok_exit) {
    response = error_response(server, 502);
  } else {
    response = parse_cgi_output(cgi.output);
    if (response.status == 502 && response.body.empty()) response = error_response(server, 502);
  }
  bool close = !req.keep_alive();
  detach_cgi(cgi);  // cgi はここで消える
  queue_response(*c, std::move(response), close);
  advance(*c);
}

// CGI を接続から切り離し、pipe を閉じる。子をもう回収していれば、表から消す（まだなら SIGCHLD を待つ）
void Server::detach_cgi(Cgi& cgi) {
  if (cgi.conn != nullptr) cgi.conn->cgi = nullptr;
  cgi.conn = nullptr;
  if (cgi.timer != 0) loop_cancel_timer(loop_, cgi.timer);
  cgi.timer = 0;
  if (cgi.in) loop_unwatch(loop_, cgi.in.get());
  if (cgi.out) loop_unwatch(loop_, cgi.out.get());
  cgi.in.reset();
  cgi.out.reset();
  if (cgi.exited) cgis_.erase(cgi.pid);  // cgi はここで消える
}

// 例: timeout 2000 ms、子が無限ループ → 2000 ms で SIGKILL、504。子の回収は、後で SIGCHLD から
void Server::on_cgi_timer(struct loop*, void* arg) {
  auto* cgi = static_cast<Cgi*>(arg);
  Server* s = cgi->owner;
  cgi->timer = 0;
  Connection* c = cgi->conn;
  ::kill(cgi->pid, SIGKILL);
  const http::Request& req = c->parser.request();
  const std::string* host = req.header("host");
  const cfg::Server& server = cfg::select_server(s->config_, c->port, host ? *host : "");
  bool close = !req.keep_alive();
  s->detach_cgi(*cgi);
  s->queue_response(*c, error_response(server, 504), close);
  s->advance(*c);
}

void Server::on_signal(struct loop* loop, int fd, unsigned, void* arg) {
  auto* s = static_cast<Server*>(arg);
  signalfd_siginfo info;
  bool child = false, stop = false;
  // 止めておいたシグナルは、同じ種類が何度来ても 1 つにまとまる。fd から読めるだけ読む
  while (::read(fd, &info, sizeof info) == static_cast<ssize_t>(sizeof info)) {
    if (info.ssi_signo == SIGCHLD) child = true;
    else stop = true;
  }
  if (child) s->reap_children();
  if (stop) loop_stop(loop);
}

// 終わった子を、全部回収する（SIGCHLD が 1 つにまとまっても取りこぼさないように、WNOHANG で 0 が返るまで）
void Server::reap_children() {
  for (;;) {
    int status = 0;
    pid_t pid = ::waitpid(-1, &status, WNOHANG);
    if (pid <= 0) return;
    auto it = cgis_.find(pid);
    if (it == cgis_.end()) continue;
    Cgi& cgi = *it->second;
    cgi.exited = true;
    cgi.wait_status = status;
    if (cgi.conn == nullptr) {
      cgis_.erase(it);  // 切り離し済み（期限切れ・接続が閉じた）。回収したので消す
      continue;
    }
    maybe_finish_cgi(cgi);
  }
}

}  // namespace web
