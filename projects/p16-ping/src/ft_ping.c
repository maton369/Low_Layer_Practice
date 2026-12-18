// 読む順番 4/4
//   前に読む: src/stats.c
//   次に読む: tests/test_units.c、tests/run_tests.sh
//   このファイルが使う: include/ping.h、getaddrinfo・socket・sendto・recvmsg・poll（Linux）
//   このファイルを使う: なし（プログラムの入口）
//
// ft_ping [-c 回数] [-i 間隔] [-W 待ち時間] [-t TTL] [-s 大きさ] [-q] [-k raw|dgram] <ホスト>
//
// ICMP を送るソケットは 2 種類ある。
//
//   種類                           | 要るもの                                  | 自分ですること
//   SOCK_DGRAM, IPPROTO_ICMP       | gid が net.ipv4.ping_group_range の中     | なし（id とチェックサムはカーネルが入れる）
//   （「ping ソケット」）           |                                           | 応答はカーネルが id で振り分けて、自分の分だけ渡す
//                                  |                                           | 誤り（TTL 切れなど）は、誤りの列（MSG_ERRQUEUE）で受ける
//   SOCK_RAW, IPPROTO_ICMP         | CAP_NET_RAW（ふつうは root）              | id・チェックサムを入れる。受けるのは IP のヘッダから。
//                                  |                                           | ほかのプロセスの ping の応答も、自分の要求のこだまも届くので、
//                                  |                                           | 自分で選ぶ。誤りは ICMP のパケットとして届く
//
// iputils と同じく、ping ソケットを先に試し、作れなければ raw にする（-k で片方に決められる）。
//
// 時間の流れ（1 つのスレッド、poll で待つ）:
//
//   0 ms        1000 ms      2000 ms      （-c 3 -i 1）
//   送 seq 1    送 seq 2     送 seq 3 ─── 待つ（最後に送ってから -W 秒、または全部の応答が来るまで）── 統計
//     ↑ 応答      ↑ 応答       ↑ 応答
//   次に送る時刻まで poll で待ち、その間に届いた応答を読む。SIGINT が来たら、そこで統計を書いて終わる。
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <linux/errqueue.h>
#include <linux/icmp.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ping.h"

static volatile sig_atomic_t g_interrupted;

static void on_sigint(int sig) {
  (void)sig;
  g_interrupted = 1;  // ハンドラでは印を立てるだけ（printf は非同期シグナル安全でない。統計は main で書く）
}

struct options {
  long count;         // 0 なら止められるまで
  double interval;    // 秒
  double linger;      // 最後に送ってから待つ秒（-W）
  int ttl;            // 0 なら変えない
  size_t datalen;
  int quiet;
  int kind;           // 0: 自動、SOCK_RAW、SOCK_DGRAM
  const char *host;
};

struct pinger {
  int fd;
  int type;           // SOCK_RAW か SOCK_DGRAM
  uint16_t id;
  struct sockaddr_in dst;
  char dst_text[INET_ADDRSTRLEN];
  const struct options *opt;
  struct stats st;
};

static void usage(void) {
  fprintf(stderr, "usage: ft_ping [-c count] [-i interval] [-W timeout] [-t ttl] [-s size] [-q] [-k raw|dgram] host\n");
  exit(2);
}

static double parse_number(const char *s, const char *what, double lo, double hi) {
  char *end;
  errno = 0;
  double v = strtod(s, &end);
  if (errno || *end || end == s || v < lo || v > hi) {
    fprintf(stderr, "ft_ping: invalid %s: '%s'\n", what, s);
    exit(2);
  }
  return v;
}

static struct options parse_args(int argc, char **argv) {
  struct options o = {.interval = 1.0, .linger = 10.0, .datalen = DEFAULT_DATALEN};
  int c;
  while ((c = getopt(argc, argv, "c:i:W:t:s:qk:")) != -1) {
    switch (c) {
      case 'c': o.count = (long)parse_number(optarg, "count", 1, 1e9); break;
      // 間隔の下限 0.01 秒（iputils は、root でなければ 0.002 秒未満を断る。ここでは誰でも 0.01 秒まで）
      case 'i': o.interval = parse_number(optarg, "interval", 0.01, 1e6); break;
      case 'W': o.linger = parse_number(optarg, "timeout", 0.001, 1e6); break;
      case 't': o.ttl = (int)parse_number(optarg, "ttl", 1, 255); break;
      case 's': o.datalen = (size_t)parse_number(optarg, "packet size", 0, MAX_DATALEN); break;
      case 'q': o.quiet = 1; break;
      case 'k':
        if (strcmp(optarg, "raw") == 0) o.kind = SOCK_RAW;
        else if (strcmp(optarg, "dgram") == 0) o.kind = SOCK_DGRAM;
        else usage();
        break;
      default: usage();
    }
  }
  if (optind != argc - 1) usage();
  o.host = argv[optind];
  return o;
}

static struct timespec now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);  // 単調な時計（時刻の合わせ直しで、往復時間が負にならない）
  return t;
}

static long diff_us(struct timespec a, struct timespec b) {
  return (long)((a.tv_sec - b.tv_sec) * 1000000L + (a.tv_nsec - b.tv_nsec) / 1000);
}

// ソケットを作る。-k がなければ ping ソケット → raw の順に試す。
//   ping ソケットが断られる理由: gid が ping_group_range の外（EACCES）。raw が断られる理由: CAP_NET_RAW がない（EPERM）
static int open_socket(struct pinger *p) {
  int kinds[2] = {SOCK_DGRAM, SOCK_RAW};
  int first_errno = 0;
  for (int i = 0; i < 2; i++) {
    if (p->opt->kind && p->opt->kind != kinds[i]) continue;
    int fd = socket(AF_INET, kinds[i] | SOCK_CLOEXEC, IPPROTO_ICMP);
    if (fd >= 0) {
      p->fd = fd;
      p->type = kinds[i];
      return 0;
    }
    if (!first_errno) first_errno = errno;
  }
  fprintf(stderr, "ft_ping: socket: %s\n", strerror(first_errno));
  return -1;
}

static int setup_socket(struct pinger *p) {
  int on = 1;
  if (p->opt->ttl && setsockopt(p->fd, IPPROTO_IP, IP_TTL, &p->opt->ttl, sizeof p->opt->ttl) < 0) {
    perror("ft_ping: setsockopt(IP_TTL)");
    return -1;
  }
  if (p->type == SOCK_DGRAM) {
    // ping ソケットでは IP のヘッダが渡らないので、応答の TTL は付随データ（cmsg）で受け取る
    setsockopt(p->fd, IPPROTO_IP, IP_RECVTTL, &on, sizeof on);
    // ICMP の誤り（TTL 切れ・届かない）を、誤りの列に入れてもらう（入れなければ、ping ソケットでは見えない）
    setsockopt(p->fd, IPPROTO_IP, IP_RECVERR, &on, sizeof on);
  } else {
    // raw ソケットに届く ICMP を、カーネルで選ぶ（ビットが立った type を捨てる）。
    // echo の応答・届かない・時間切れ・引数の誤りだけを通す（自分の要求のこだま type 8 などを、受け取らずに済む）
    struct icmp_filter filt = {.data = ~((1u << ICMP_ECHOREPLY) | (1u << ICMP_DEST_UNREACH) | (1u << ICMP_TIME_EXCEEDED) |
                                         (1u << ICMP_PARAMETERPROB))};
    setsockopt(p->fd, SOL_RAW, ICMP_FILTER, &filt, sizeof filt);
  }
  return 0;
}

// echo の要求を 1 つ送る。失敗なら −1（理由は書いた）
static int send_echo(struct pinger *p, uint16_t seq) {
  uint8_t buf[ICMP_HDR_LEN + MAX_DATALEN];
  struct timespec t = now();
  size_t len = build_echo(buf, sizeof buf, p->id, seq, &t, p->opt->datalen);
  // seq が一周して同じ番号を使い直すとき、前の応答の印を消す（重複と見誤らないように）
  stats_forget(&p->st, seq);
  if (sendto(p->fd, buf, len, 0, (struct sockaddr *)&p->dst, sizeof p->dst) < 0) {
    fprintf(stderr, "ft_ping: sendto: %s\n", strerror(errno));
    return -1;
  }
  p->st.transmitted++;
  return 0;
}

static void print_reply(struct pinger *p, const struct reply *r, const char *from) {
  struct timespec t = now();
  long rtt = r->has_time ? diff_us(t, r->sent) : 0;
  if (rtt < 0) rtt = 0;  // 壊れた時刻（チェックサムの合わない応答など）
  int dup = 0;
  if (r->bad_checksum)
    p->st.corrupted++;
  else
    dup = stats_add_reply(&p->st, r->seq, rtt);
  if (p->opt->quiet) return;
  printf("%zu bytes from %s: icmp_seq=%u", r->icmp_len, from, r->seq);
  if (r->ttl >= 0) printf(" ttl=%d", r->ttl);
  if (r->icmp_len < p->opt->datalen + ICMP_HDR_LEN) {
    printf(" (truncated)\n");
    return;
  }
  if (r->has_time) {
    char tbuf[32];
    format_rtt(tbuf, sizeof tbuf, rtt);
    printf(" time=%s ms", tbuf);
  }
  if (dup) printf(" (DUP!)");
  if (r->bad_checksum) printf(" (BAD CHECKSUM!)");
  printf("\n");
}

static void print_error(struct pinger *p, uint16_t seq, const char *from, uint8_t type, uint8_t code, uint32_t info) {
  p->st.errors++;
  if (p->opt->quiet) return;
  char text[96];
  format_icmp_error(text, sizeof text, type, code, info);
  printf("From %s icmp_seq=%u %s\n", from, seq, text);
}

// 届いているものを、EAGAIN まで読む
static void receive(struct pinger *p) {
  uint8_t buf[65536];
  char control[256];
  for (;;) {
    struct sockaddr_in from;
    struct iovec iov = {buf, sizeof buf};
    struct msghdr msg = {.msg_name = &from, .msg_namelen = sizeof from, .msg_iov = &iov, .msg_iovlen = 1,
                         .msg_control = control, .msg_controllen = sizeof control};
    ssize_t n = recvmsg(p->fd, &msg, MSG_DONTWAIT);
    if (n < 0) return;  // EAGAIN（もうない）、EINTR、そのほか
    char from_text[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &from.sin_addr, from_text, sizeof from_text);
    struct reply r = {.ttl = -1};
    if (p->type == SOCK_RAW) {
      parse_raw(buf, (size_t)n, p->id, &r);
    } else {
      for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c))
        if (c->cmsg_level == IPPROTO_IP && c->cmsg_type == IP_TTL) memcpy(&r.ttl, CMSG_DATA(c), sizeof r.ttl);
      parse_dgram(buf, (size_t)n, &r);
    }
    if (r.kind == REPLY_ECHO) print_reply(p, &r, from_text);
    else if (r.kind == REPLY_ERROR) print_error(p, r.seq, from_text, r.type, r.code, r.info);
    // 全部の要求に答えがそろったら、まだ届いているもの（重複）は読まずに終わる（iputils は 1 つ読むごとに終わりを
    // 確かめるので、そろった後の重複を数えない。それに合わせる）
    if (p->opt->count && p->st.received + p->st.errors >= p->opt->count) return;
  }
}

// ping ソケットの誤りの列を読む。
//   本文: 送った自分の echo の要求（そこから seq が分かる）
//   付随データ IP_RECVERR: sock_extended_err（どこから: ICMP か手元か、ICMP の type・code・info）と、
//                          その後ろに誤りを送ってきた機械のアドレス（SO_EE_OFFENDER）
static void receive_errors(struct pinger *p) {
  uint8_t buf[ICMP_HDR_LEN + MAX_DATALEN];
  char control[512];
  for (;;) {
    struct sockaddr_in target;
    struct iovec iov = {buf, sizeof buf};
    struct msghdr msg = {.msg_name = &target, .msg_namelen = sizeof target, .msg_iov = &iov, .msg_iovlen = 1,
                         .msg_control = control, .msg_controllen = sizeof control};
    ssize_t n = recvmsg(p->fd, &msg, MSG_ERRQUEUE | MSG_DONTWAIT);
    if (n < 0) return;
    struct sock_extended_err *e = NULL;
    for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c))
      if (c->cmsg_level == IPPROTO_IP && c->cmsg_type == IP_RECVERR) e = (struct sock_extended_err *)CMSG_DATA(c);
    if (e == NULL || n < ICMP_HDR_LEN) continue;
    uint16_t seq = (uint16_t)(buf[6] << 8 | buf[7]);
    if (e->ee_origin == SO_EE_ORIGIN_ICMP) {
      struct sockaddr_in *offender = (struct sockaddr_in *)SO_EE_OFFENDER(e);
      char from_text[INET_ADDRSTRLEN];
      inet_ntop(AF_INET, &offender->sin_addr, from_text, sizeof from_text);
      print_error(p, seq, from_text, e->ee_type, e->ee_code, e->ee_info);
    } else if (e->ee_origin == SO_EE_ORIGIN_LOCAL) {
      p->st.errors++;
      fprintf(stderr, "ft_ping: local error: %s\n", strerror((int)e->ee_errno));
    }
  }
}

int main(int argc, char **argv) {
  struct options opt = parse_args(argc, argv);
  struct pinger p = {.opt = &opt, .id = (uint16_t)getpid()};
  stats_init(&p.st);

  // 名前を IPv4 のアドレスにする（例: "localhost" → 127.0.0.1）
  struct addrinfo hints = {.ai_family = AF_INET}, *res;
  int gai = getaddrinfo(opt.host, NULL, &hints, &res);
  if (gai != 0) {
    fprintf(stderr, "ft_ping: %s: %s\n", opt.host, gai_strerror(gai));
    return 2;
  }
  memcpy(&p.dst, res->ai_addr, sizeof p.dst);
  freeaddrinfo(res);
  inet_ntop(AF_INET, &p.dst.sin_addr, p.dst_text, sizeof p.dst_text);

  if (open_socket(&p) < 0 || setup_socket(&p) < 0) return 2;
  struct sigaction sa = {.sa_handler = on_sigint};  // SA_RESTART なし: poll を EINTR で起こす
  sigaction(SIGINT, &sa, NULL);

  printf("PING %s (%s) %zu(%zu) bytes of data.\n", opt.host, p.dst_text, opt.datalen, opt.datalen + 28);
  fflush(stdout);

  struct timespec start = now(), next_send = start, last_send = start;
  long interval_ns = (long)(opt.interval * 1e9), linger_us = (long)(opt.linger * 1e6);
  uint16_t seq = 0;
  while (!g_interrupted) {
    // 全部の要求に、応答か誤りが返った
    if (opt.count && p.st.received + p.st.errors >= opt.count) break;
    struct timespec t = now();
    int more = !opt.count || p.st.transmitted < opt.count;
    if (more && diff_us(t, next_send) >= 0) {
      if (send_echo(&p, ++seq) < 0 && p.st.transmitted == 0) return 2;  // 最初から送れない（経路がない、など）
      last_send = t;
      // 次に送る時刻は「前の予定 + 間隔」（今 + 間隔にすると、遅れが積み重なって間隔が延びていく）
      next_send.tv_nsec += interval_ns % 1000000000L;
      next_send.tv_sec += interval_ns / 1000000000L + next_send.tv_nsec / 1000000000L;
      next_send.tv_nsec %= 1000000000L;
      fflush(stdout);
      continue;
    }
    // 待つ時間: まだ送るなら次の送信まで。送り終えたなら、最後の送信から linger まで
    long wait_us = more ? diff_us(next_send, t) : linger_us - diff_us(t, last_send);
    if (!more && wait_us <= 0) break;
    struct pollfd pfd = {.fd = p.fd, .events = POLLIN};
    int r = poll(&pfd, 1, (int)((wait_us + 999) / 1000));
    if (r < 0) continue;  // EINTR（SIGINT）
    if (pfd.revents & POLLERR) receive_errors(&p);  // 誤りの列に何かある（ping ソケット）
    if (pfd.revents & POLLIN) receive(&p);
    fflush(stdout);
  }

  // "time" は、最初に送ってから最後に送るまで（iputils の cur_time − start_time と同じ）
  long elapsed_ms = (diff_us(last_send, start) + 500) / 1000;
  char summary[512];
  format_summary(summary, sizeof summary, &p.st, elapsed_ms);
  printf("\n--- %s ping statistics ---\n%s", opt.host, summary);
  close(p.fd);
  return p.st.received ? 0 : 1;
}
