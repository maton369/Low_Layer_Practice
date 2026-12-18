// 読む順番 3/4
//   前に読む: src/icmp.c
//   次に読む: src/ft_ping.c
//   このファイルが使う: include/ping.h
//   このファイルを使う: src/ft_ping.c、tests/test_units.c
//
// 往復時間の統計と、表示の形。iputils 20250605 の ping_common.c（gather_statistics・finish）と同じ計算にする。
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "ping.h"

void stats_init(struct stats *s) {
  memset(s, 0, sizeof *s);
  s->tmin = LONG_MAX;
}

// 例: seq 1 に 45 µs → received 1、tsum 45、tsum2 2025。もう一度 seq 1 に 50 µs → 重複（duplicates 1）、tsum 95
// 重複も往復時間の統計に入れる（iputils の finish が total = nreceived + nrepeats で割る）
int stats_add_reply(struct stats *s, uint16_t seq, long rtt_us) {
  uint8_t bit = (uint8_t)(1u << (seq % 8));
  int dup = (s->seen[seq / 8] & bit) != 0;
  if (dup) {
    s->duplicates++;
  } else {
    s->seen[seq / 8] |= bit;
    s->received++;
  }
  s->tsum += (double)rtt_us;
  s->tsum2 += (double)rtt_us * (double)rtt_us;
  if (rtt_us < s->tmin) s->tmin = rtt_us;
  if (rtt_us > s->tmax) s->tmax = rtt_us;
  return dup;
}

void stats_forget(struct stats *s, uint16_t seq) { s->seen[seq / 8] &= (uint8_t)~(1u << (seq % 8)); }

// 例（iputils の桁の決め方）:
//   rtt_us | 表示
//   45     | "0.045"
//   1234   | "1.23"（1 ms 以上: 小数 2 桁、四捨五入）
//   12345  | "12.3"（10 ms 以上: 1 桁）
//   104757 | "105"（100 ms 以上: 整数）
void format_rtt(char *buf, size_t cap, long t) {
  if (t >= 100000 - 50)
    snprintf(buf, cap, "%ld", (t + 500) / 1000);
  else if (t >= 10000 - 5)
    snprintf(buf, cap, "%ld.%01ld", (t + 50) / 1000, ((t + 50) % 1000) / 100);
  else if (t >= 1000)
    snprintf(buf, cap, "%ld.%02ld", (t + 5) / 1000, ((t + 5) % 1000) / 10);
  else
    snprintf(buf, cap, "%ld.%03ld", t / 1000, t % 1000);
}

// 平方根の整数版（ニュートン法。iputils の llsqrt と同じ）
static long llsqrt(long long a) {
  long long prev = LLONG_MAX;
  long long x = a;
  if (x > 0) {
    while (x < prev) {
      prev = x;
      x = (x + (a / x)) / 2;
    }
  }
  return (long)x;
}

// 例: 送 3・受 3、往復 40・45・50 µs、経過 406 ms →
//   （応答が 0 なら、1 行目の後に空行）
//   "3 packets transmitted, 3 received, 0% packet loss, time 406ms\n"
//   "rtt min/avg/max/mdev = 0.040/0.045/0.050/0.004 ms\n"
// mdev は標準偏差（sqrt(2 乗の平均 − 平均の 2 乗)）。名前は「平均偏差」に見えるが、計算は標準偏差
void format_summary(char *buf, size_t cap, const struct stats *s, long elapsed_ms) {
  size_t n = 0;
#define APPEND(...) n += (size_t)snprintf(buf + n, n < cap ? cap - n : 0, __VA_ARGS__)
  APPEND("%ld packets transmitted, %ld received", s->transmitted, s->received);
  if (s->duplicates) APPEND(", +%ld duplicates", s->duplicates);
  if (s->corrupted) APPEND(", +%ld corrupted", s->corrupted);
  if (s->errors) APPEND(", +%ld errors", s->errors);
  if (s->transmitted) {
    // float に落としてから %g（iputils と同じ。1/3 の損失は "33.3333%"）
    float loss = (float)((double)(s->transmitted - s->received) * 100.0 / (double)s->transmitted);
    APPEND(", %g%% packet loss, time %ldms", (double)loss, elapsed_ms);
  }
  APPEND("\n");
  if (s->received) {
    long total = s->received + s->duplicates;
    long tmavg = (long)(s->tsum / (double)total);
    long long tmvar;
    // tsum が小さいうちは、この順で計算する（整数の丸めの誤差を小さくする。iputils のコメントの通り）
    if (s->tsum < INT_MAX)
      tmvar = (long long)((s->tsum2 - ((s->tsum * s->tsum) / (double)total)) / (double)total);
    else
      tmvar = (long long)((s->tsum2 / (double)total) - (double)tmavg * (double)tmavg);
    long tmdev = llsqrt(tmvar);
    APPEND("rtt min/avg/max/mdev = %ld.%03ld/%ld.%03ld/%ld.%03ld/%ld.%03ld ms\n", s->tmin / 1000, s->tmin % 1000,
           tmavg / 1000, tmavg % 1000, s->tmax / 1000, s->tmax % 1000, tmdev / 1000, tmdev % 1000);
  } else {
    // 応答がなければ、空の行で終わる（iputils の finish は、rtt の行の後に改行を書く作りで、rtt の行がないと空行が残る）
    APPEND("\n");
  }
#undef APPEND
}

// iputils の pr_icmph の文（-v なしで出るもの）
void format_icmp_error(char *buf, size_t cap, uint8_t type, uint8_t code, uint32_t info) {
  static const char *unreach[] = {
      "Destination Net Unreachable",        "Destination Host Unreachable",
      "Destination Protocol Unreachable",   "Destination Port Unreachable",
      NULL /* 4: Frag needed（mtu を書く）*/, "Source Route Failed",
      "Destination Net Unknown",            "Destination Host Unknown",
      "Source Host Isolated",               "Destination Net Prohibited",
      "Destination Host Prohibited",        "Destination Net Unreachable for Type of Service",
      "Destination Host Unreachable for Type of Service", "Packet filtered",
      "Precedence Violation",               "Precedence Cutoff",
  };
  if (type == 3) {
    if (code == 4)
      snprintf(buf, cap, "Frag needed and DF set (mtu = %u)", info);
    else if (code < sizeof unreach / sizeof unreach[0])
      snprintf(buf, cap, "%s", unreach[code]);
    else
      snprintf(buf, cap, "Dest Unreachable, Bad Code: %d", code);
  } else if (type == 11) {
    if (code == 0)
      snprintf(buf, cap, "Time to live exceeded");
    else if (code == 1)
      snprintf(buf, cap, "Frag reassembly time exceeded");
    else
      snprintf(buf, cap, "Time exceeded, Bad Code: %d", code);
  } else if (type == 12) {
    snprintf(buf, cap, "Parameter problem: pointer = %u", info >> 24);
  } else {
    snprintf(buf, cap, "Bad ICMP type: %d", type);
  }
}
