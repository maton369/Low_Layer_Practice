// 読む順番 2/4
//   前に読む: include/ping.h
//   次に読む: src/stats.c
//   このファイルが使う: include/ping.h
//   このファイルを使う: src/ft_ping.c、tests/test_units.c
//
// ICMP の echo を組み立て、受け取ったものを解く。ソケットには触れない。
#include <string.h>

#include "ping.h"

// 例: 4 バイト [00 01][f2 03] → 0x0001 + 0xf203 = 0xf204 → 1 の補数 0x0dfb
//     奇数のとき、最後の 1 バイトは上位に置く: [ab] → 0xab00
//
// 1 の補数の和: 16 ビットを超えた桁（桁上がり）を、下に足し戻す。
//   例: 0xffff + 0x0002 = 0x1_0001 → 0x0001 + 0x1 = 0x0002
// この足し方は、バイトをどちらの順で 16 ビットにまとめても、結果のバイトの並びが同じになる（RFC 1071 2 節の B）。
// ここではネットワークのバイト順（先のバイトが上位）でまとめ、結果も上位から buf に書く（build_echo）。
uint16_t icmp_checksum(const void *data, size_t len) {
  const uint8_t *p = data;
  uint32_t sum = 0;
  // 2 バイトずつ足す
  //   回 | p の 2 バイト | sum
  //   1  | 00 01         | 0x00001
  //   2  | f2 03         | 0x0f204
  while (len >= 2) {
    sum += (uint32_t)(p[0] << 8 | p[1]);
    p += 2;
    len -= 2;
  }
  if (len == 1) sum += (uint32_t)(p[0] << 8);
  // 桁上がりを下に足し戻す（2 回で必ず 16 ビットに収まる。1 回目で 0x1_fffe 以下になり、2 回目で 0xffff 以下）
  sum = (sum & 0xffff) + (sum >> 16);
  sum = (sum & 0xffff) + (sum >> 16);
  return (uint16_t)~sum;
}

// 例: id 0x1234、seq 1、datalen 56 → 64 バイト
//   [08 00][ck ck][12 34][00 01][送った時刻 16 バイト][10 11 12 … 37]
//    type code チェックサム id  seq   データ（i 番目に i。先頭 16 バイトは時刻で上書き）
size_t build_echo(uint8_t *buf, size_t cap, uint16_t id, uint16_t seq, const struct timespec *sent, size_t datalen) {
  size_t len = ICMP_HDR_LEN + datalen;
  if (cap < len) return 0;
  buf[0] = 8;  // echo の要求
  buf[1] = 0;
  buf[2] = buf[3] = 0;  // チェックサムは、欄を 0 にして計算する
  buf[4] = (uint8_t)(id >> 8);
  buf[5] = (uint8_t)id;
  buf[6] = (uint8_t)(seq >> 8);
  buf[7] = (uint8_t)seq;
  for (size_t i = 0; i < datalen; i++) buf[ICMP_HDR_LEN + i] = (uint8_t)i;
  // 時刻は、この機械のメモリの形のまま入れる（相手は中身を見ずに返すので、バイト順をそろえなくてよい）
  if (datalen >= sizeof *sent) memcpy(buf + ICMP_HDR_LEN, sent, sizeof *sent);
  uint16_t ck = icmp_checksum(buf, len);
  buf[2] = (uint8_t)(ck >> 8);
  buf[3] = (uint8_t)ck;
  return len;
}

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

// ICMP の部分（icmp から len バイト）を解く。check_id なら、id が自分のものかを確かめる。
//
//   echo の応答（type 0）      → id・seq・データの時刻
//   誤り（type 3・11・12）    → [type code ck 4 バイト][届かなかった IP のヘッダ][届かなかった ICMP の先頭 8 バイト]
//                                後ろの 2 つが「自分の要求」なら、その seq の誤り
//   echo の要求（type 8）     → 無視（raw ソケットは、lo の上の自分の要求も受け取る）
static void parse_icmp(const uint8_t *icmp, size_t len, int check_id, uint16_t id, struct reply *out) {
  int ttl = out->ttl;
  memset(out, 0, sizeof *out);
  out->ttl = ttl;
  out->kind = REPLY_IGNORE;
  if (len < ICMP_HDR_LEN) return;
  uint8_t type = icmp[0];
  if (type == 0) {
    if (check_id && be16(icmp + 4) != id) return;  // ほかのプロセスの ping への応答
    out->kind = REPLY_ECHO;
    out->seq = be16(icmp + 6);
    out->icmp_len = len;
    // 欄を含めて計算して 0 なら正しい（受ける側の確かめ方）
    out->bad_checksum = icmp_checksum(icmp, len) != 0;
    if (len >= ICMP_HDR_LEN + sizeof out->sent) {
      memcpy(&out->sent, icmp + ICMP_HDR_LEN, sizeof out->sent);
      out->has_time = 1;
    }
    return;
  }
  if (type == 3 || type == 11 || type == 12) {
    const uint8_t *inner = icmp + ICMP_HDR_LEN;
    if (len < ICMP_HDR_LEN + 20 + 8) return;
    size_t ihl = (size_t)(inner[0] & 0x0f) * 4;
    if (ihl < 20 || len < ICMP_HDR_LEN + ihl + 8) return;
    const uint8_t *orig = inner + ihl;
    // 中の IP の proto が ICMP（1）で、中の ICMP が echo の要求（8）でなければ、自分の ping の誤りではない
    if (inner[9] != 1 || orig[0] != 8) return;
    if (check_id && be16(orig + 4) != id) return;
    out->kind = REPLY_ERROR;
    out->seq = be16(orig + 6);
    out->type = type;
    out->code = icmp[1];
    out->info = (uint32_t)icmp[4] << 24 | (uint32_t)icmp[5] << 16 | (uint32_t)icmp[6] << 8 | icmp[7];
    out->bad_checksum = icmp_checksum(icmp, len) != 0;
  }
}

// 例: 84 バイト [45 00 00 54 … 40 01 …（TTL 64、proto 1）][ICMP 64 バイト] → IHL 5 → ICMP は 20 バイト目から
void parse_raw(const uint8_t *pkt, size_t len, uint16_t id, struct reply *out) {
  out->kind = REPLY_IGNORE;
  if (len < 20 || pkt[0] >> 4 != 4) return;
  size_t hlen = (size_t)(pkt[0] & 0x0f) * 4;
  if (hlen < 20 || len < hlen + ICMP_HDR_LEN) return;
  out->ttl = pkt[8];
  parse_icmp(pkt + hlen, len - hlen, 1, id, out);
}

void parse_dgram(const uint8_t *icmp, size_t len, struct reply *out) {
  parse_icmp(icmp, len, 0, 0, out);
}
