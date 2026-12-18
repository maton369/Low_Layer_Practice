// p16-ping の単体テスト: チェックサム、echo の組み立てと解析、統計と表示の形（ソケットを使わない部分）。
#include <stdio.h>
#include <string.h>

#include "ping.h"

static int g_pass, g_fail;
#define CHECK(name, cond)                                         \
  do {                                                            \
    if (cond) {                                                   \
      ++g_pass;                                                   \
      printf("  OK   %s\n", name);                                \
    } else {                                                      \
      ++g_fail;                                                   \
      printf("  FAIL %s（%s:%d）\n", name, __FILE__, __LINE__);   \
    }                                                             \
  } while (0)

// IPv4 のヘッダ（ihl × 4 バイト、TTL 64、proto 1）を icmp の前に付ける
static size_t wrap_ip(uint8_t *out, const uint8_t *icmp, size_t len, int ihl) {
  memset(out, 0, (size_t)ihl * 4);
  out[0] = (uint8_t)(0x40 | ihl);
  out[8] = 64;
  out[9] = 1;
  memcpy(out + ihl * 4, icmp, len);
  return (size_t)ihl * 4 + len;
}

// echo の要求を、応答に変える（type 0、チェックサムを計算し直す）
static void make_reply(uint8_t *icmp, size_t len) {
  icmp[0] = 0;
  icmp[2] = icmp[3] = 0;
  uint16_t ck = icmp_checksum(icmp, len);
  icmp[2] = (uint8_t)(ck >> 8);
  icmp[3] = (uint8_t)ck;
}

static void checksum_tests(void) {
  printf("--- チェックサム\n");
  // RFC 1071 3 節の例: 00 01 f2 03 f4 f5 f6 f7 の和は 0xddf2 → チェックサムは 1 の補数 0x220d
  const uint8_t rfc[] = {0x00, 0x01, 0xf2, 0x03, 0xf4, 0xf5, 0xf6, 0xf7};
  CHECK("RFC 1071 の例（和 0xddf2 → 0x220d）", icmp_checksum(rfc, sizeof rfc) == 0x220d);
  const uint8_t odd[] = {0x01, 0x02, 0x03};  // 0x0102 + 0x0300 = 0x0402 → 0xfbfd
  CHECK("奇数の長さ: 最後の 1 バイトを上位に置く", icmp_checksum(odd, sizeof odd) == 0xfbfd);
  const uint8_t carry[] = {0xff, 0xff, 0x00, 0x02};  // 0xffff + 0x0002 = 0x10001 → 0x0002 → 0xfffd
  CHECK("桁上がりを下に足し戻す", icmp_checksum(carry, sizeof carry) == 0xfffd);
  uint8_t buf[64];
  struct timespec t = {12, 345};
  size_t n = build_echo(buf, sizeof buf, 0x1234, 7, &t, 56);
  CHECK("組んだ要求は、欄を含めて計算すると 0（受ける側の確かめ方）", n == 64 && icmp_checksum(buf, n) == 0);
  CHECK("要求の欄: type 8、id・seq はネットワークのバイト順", buf[0] == 8 && buf[4] == 0x12 && buf[5] == 0x34 && buf[6] == 0 && buf[7] == 7);
  CHECK("データ: 先頭 16 バイトに時刻、その後ろは i 番目に i", memcmp(buf + 8, &t, sizeof t) == 0 && buf[8 + 16] == 16 && buf[8 + 55] == 55);
  CHECK("容量が足りなければ 0", build_echo(buf, 63, 1, 1, &t, 56) == 0);
}

static void parse_tests(void) {
  printf("--- 応答の解析\n");
  uint8_t icmp[64], pkt[128];
  struct timespec t = {100, 200};
  size_t n = build_echo(icmp, sizeof icmp, 0x4242, 3, &t, 56);
  make_reply(icmp, n);
  struct reply r = {.ttl = -1};
  size_t len = wrap_ip(pkt, icmp, n, 5);
  parse_raw(pkt, len, 0x4242, &r);
  CHECK("raw: 自分の応答（seq・TTL・長さ・時刻）",
        r.kind == REPLY_ECHO && r.seq == 3 && r.ttl == 64 && r.icmp_len == 64 && r.has_time && r.sent.tv_sec == 100 &&
            !r.bad_checksum);
  len = wrap_ip(pkt, icmp, n, 6);
  parse_raw(pkt, len, 0x4242, &r);
  CHECK("raw: IP のオプション付き（IHL 6）でも、ICMP の始まりを IHL から求める", r.kind == REPLY_ECHO && r.seq == 3);
  parse_raw(pkt, len, 0x9999, &r);
  CHECK("raw: id が違う（ほかのプロセスの ping）→ 無視", r.kind == REPLY_IGNORE);
  icmp[0] = 8;
  len = wrap_ip(pkt, icmp, n, 5);
  parse_raw(pkt, len, 0x4242, &r);
  CHECK("raw: echo の要求（lo の上の自分の要求のこだま）→ 無視", r.kind == REPLY_IGNORE);
  make_reply(icmp, n);
  icmp[40] ^= 0xff;
  len = wrap_ip(pkt, icmp, n, 5);
  parse_raw(pkt, len, 0x4242, &r);
  CHECK("raw: 中身が壊れていれば、チェックサムの誤りとして知らせる", r.kind == REPLY_ECHO && r.bad_checksum);
  icmp[40] ^= 0xff;
  r.ttl = 55;
  parse_dgram(icmp, n, &r);
  CHECK("dgram: IP のヘッダなし、id は見ない、TTL は呼び出し元の値のまま", r.kind == REPLY_ECHO && r.seq == 3 && r.ttl == 55);
  // 記録が短い: どの長さでも壊れず、ICMP の 8 バイトに足りなければ無視
  len = wrap_ip(pkt, icmp, n, 5);
  int ok = 1;
  for (size_t cut = 0; cut <= len; cut++) {
    struct reply c = {.ttl = -1};
    parse_raw(pkt, cut, 0x4242, &c);
    if (cut < 28 && c.kind != REPLY_IGNORE) ok = 0;
    if (cut >= 28 && cut < len && c.kind == REPLY_ECHO && c.icmp_len != cut - 20) ok = 0;
  }
  CHECK("raw: 途中で切れたパケット（0〜84 バイト）でも壊れない", ok);

  // 時間切れの誤り: [11 0 ck 0000][届かなかった IP 20 バイト][届かなかった ICMP 先頭 8 バイト]
  uint8_t req[64], err[8 + 20 + 8];
  build_echo(req, sizeof req, 0x4242, 9, &t, 56);
  memset(err, 0, sizeof err);
  err[0] = 11;
  wrap_ip(err + 8, req, 8, 5);
  uint16_t ck = icmp_checksum(err, sizeof err);
  err[2] = (uint8_t)(ck >> 8);
  err[3] = (uint8_t)ck;
  len = wrap_ip(pkt, err, sizeof err, 5);
  parse_raw(pkt, len, 0x4242, &r);
  CHECK("raw: TTL 切れの誤り → 中の自分の要求の seq", r.kind == REPLY_ERROR && r.seq == 9 && r.type == 11 && r.code == 0);
  parse_raw(pkt, len, 0x1111, &r);
  CHECK("raw: ほかのプロセスの要求の誤り → 無視", r.kind == REPLY_IGNORE);
}

static void stats_tests(void) {
  printf("--- 統計と表示\n");
  struct stats s;
  stats_init(&s);
  s.transmitted = 3;
  stats_add_reply(&s, 1, 40);
  stats_add_reply(&s, 2, 45);
  stats_add_reply(&s, 3, 50);
  char out[512];
  format_summary(out, sizeof out, &s, 406);
  CHECK("3 つ受けた: 損失 0%、mdev は標準偏差（4 µs）",
        strcmp(out, "3 packets transmitted, 3 received, 0% packet loss, time 406ms\n"
                    "rtt min/avg/max/mdev = 0.040/0.045/0.050/0.004 ms\n") == 0);
  CHECK("同じ seq の 2 つ目は重複", stats_add_reply(&s, 2, 60) == 1 && s.duplicates == 1 && s.received == 3);
  stats_forget(&s, 2);
  CHECK("seq の印を消せば、重複ではない", stats_add_reply(&s, 2, 60) == 0);

  stats_init(&s);
  s.transmitted = 3;
  stats_add_reply(&s, 1, 1000);
  format_summary(out, sizeof out, &s, 2003);
  CHECK("3 つのうち 2 つを失う: 66.6667%（float に落として %g）", strstr(out, ", 66.6667% packet loss, time 2003ms") != NULL);
  stats_init(&s);
  s.transmitted = 10;
  s.errors = 2;
  format_summary(out, sizeof out, &s, 900);
  CHECK("応答なし・誤り 2: rtt の行の代わりに空行（iputils と同じ）",
        strcmp(out, "10 packets transmitted, 0 received, +2 errors, 100% packet loss, time 900ms\n\n") == 0);

  const struct {
    long us;
    const char *want;
  } cases[] = {{45, "0.045"},   {999, "0.999"},  {1000, "1.00"},   {1234, "1.23"},  {9994, "9.99"},
               {9995, "10.0"},  {12345, "12.3"}, {99949, "99.9"}, {99950, "100"},  {104757, "105"}};
  int ok = 1;
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    char b[32];
    format_rtt(b, sizeof b, cases[i].us);
    if (strcmp(b, cases[i].want) != 0) {
      printf("       %ld µs → \"%s\"（期待 \"%s\"）\n", cases[i].us, b, cases[i].want);
      ok = 0;
    }
  }
  CHECK("往復時間の桁（100 ms 以上は整数、10 ms 以上は 1 桁、1 ms 以上は 2 桁、未満は 3 桁。四捨五入の境目）", ok);
  char e[96];
  format_icmp_error(e, sizeof e, 11, 0, 0);
  int good = strcmp(e, "Time to live exceeded") == 0;
  format_icmp_error(e, sizeof e, 3, 1, 0);
  good = good && strcmp(e, "Destination Host Unreachable") == 0;
  format_icmp_error(e, sizeof e, 3, 13, 0);
  good = good && strcmp(e, "Packet filtered") == 0;
  format_icmp_error(e, sizeof e, 3, 4, 1400);
  good = good && strcmp(e, "Frag needed and DF set (mtu = 1400)") == 0;
  CHECK("ICMP の誤りの文（iputils と同じ）", good);
}

int main(void) {
  checksum_tests();
  parse_tests();
  stats_tests();
  printf("p16-ping units: %d/%d cases passed\n", g_pass, g_pass + g_fail);
  return g_fail == 0 ? 0 : 1;
}
