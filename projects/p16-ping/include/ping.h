// 読む順番 1/4（全体の順番と前提は docs/ping_basics.md の「読む順番」）
//   前に読む: docs/ping_basics.md
//   次に読む: src/icmp.c
//   このファイルが使う: なし（C の標準ライブラリだけ）
//   このファイルを使う: src/icmp.c、src/stats.c、src/ft_ping.c、tests/test_units.c
//
// ft_ping の約束（この課題の仕様。変更しない）。ソケットに触れない部分（組み立て・解析・統計・表示の形）だけを
// ここに集め、単体テストで確かめられるようにする。ソケットと時間の流れは src/ft_ping.c。
//
//   ICMP の echo（要求 type 8・応答 type 0）
//   ┌ type 1 ┬ code 1 ┬ チェックサム 2 ┬ id 2 ┬ seq 2 ┬ データ（既定 56 バイト）                        ┐
//                                                    └ 先頭 16 バイト: 送った時刻（struct timespec）、残り: i 番目に i
//   応答は、要求のデータをそのまま返す（RFC 792）。そこで送った時刻をデータに入れておけば、応答から往復時間が分かる
//   （送った時刻を手元の表に持たなくてよい。順番が入れ替わっても、どの要求の応答かを seq で知れる）。
#ifndef FT_PING_H
#define FT_PING_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define ICMP_HDR_LEN 8
#define DEFAULT_DATALEN 56
#define MAX_DATALEN 65507  // IPv4 の最大 65535 − IP 20 − ICMP 8
#define SEQ_WINDOW 65536   // seq は 16 ビット。重複の表は、この大きさで一周する

// RFC 1071 のインターネットチェックサム（16 ビットずつの 1 の補数の和の、1 の補数）。
// 送る側は、チェックサムの欄を 0 にして計算し、欄に入れる。受ける側は、欄を含めて計算し、0 なら正しい。
uint16_t icmp_checksum(const void *data, size_t len);

// echo の要求を buf に組む（チェックサムも入れる）。組んだ長さ（8 + datalen）を返す。cap が足りなければ 0。
//   id・seq はネットワークのバイト順で書く。sent はデータの先頭に入れる（datalen が 16 未満なら入れない）
size_t build_echo(uint8_t *buf, size_t cap, uint16_t id, uint16_t seq, const struct timespec *sent, size_t datalen);

enum reply_kind {
  REPLY_IGNORE,  // 自分あてでない（ほかの ping の応答、自分の要求のこだま、知らない type、短すぎる）
  REPLY_ECHO,    // 自分の要求への応答
  REPLY_ERROR,   // 自分の要求に対する ICMP の誤り（宛先に届かない、TTL 切れ）
};

struct reply {
  enum reply_kind kind;
  uint16_t seq;
  int ttl;              // 応答の IP の TTL（分からなければ −1）
  size_t icmp_len;      // ICMP の部分の長さ（"64 bytes from" の 64）
  int bad_checksum;     // チェックサムが合わない
  int has_time;         // データに送った時刻があった
  struct timespec sent;
  uint8_t type, code;   // REPLY_ERROR のときの、誤りの type・code
  uint32_t info;        // 誤りの追加の値（Frag needed の mtu）
};

// raw ソケットで受けたもの（IP のヘッダから）を解く。id は自分の id（ほかのプロセスの ping の応答を除くため）。
//   誤りの ICMP は、中に入っている「届かなかった自分の要求」の id・seq で、自分のものかを見る
void parse_raw(const uint8_t *pkt, size_t len, uint16_t id, struct reply *out);

// ICMP のデータグラムソケット（SOCK_DGRAM, IPPROTO_ICMP）で受けたもの（ICMP から。IP のヘッダはない）を解く。
// id は確かめない（カーネルが、ソケットごとの id で振り分けて渡す）。ttl は呼び出し元が cmsg から入れる
void parse_dgram(const uint8_t *icmp, size_t len, struct reply *out);

// 往復時間の統計（iputils と同じ計算。µs の整数で足す）
struct stats {
  long transmitted, received, duplicates, errors, corrupted;
  double tsum;       // 往復時間の和（µs。iputils と同じく double で持つ: 平均と分散の丸め方を同じにする）
  double tsum2;      // 往復時間の 2 乗の和
  long tmin, tmax;
  uint8_t seen[SEQ_WINDOW / 8];  // 応答を受けた seq（重複を見分ける）
};

void stats_init(struct stats *s);
// 応答 1 つを数える。重複なら 1 を返す（往復時間は、重複も統計に入れる。iputils と同じ）
int stats_add_reply(struct stats *s, uint16_t seq, long rtt_us);
// seq の印を消す（seq が一周して、同じ番号の新しい要求を送るとき）
void stats_forget(struct stats *s, uint16_t seq);

// " time=0.045 ms" の数の部分（iputils の桁の決め方: 100 ms 以上は整数、10 ms 以上は小数 1 桁、1 ms 以上は 2 桁、未満は 3 桁）
void format_rtt(char *buf, size_t cap, long rtt_us);
// 統計の 2 行（"3 packets transmitted, …" と "rtt min/avg/max/mdev = …"。受けていなければ 1 行目だけ）
void format_summary(char *buf, size_t cap, const struct stats *s, long elapsed_ms);
// ICMP の誤りの文（"Time to live exceeded" など。改行なし）
void format_icmp_error(char *buf, size_t cap, uint8_t type, uint8_t code, uint32_t info);

#endif
