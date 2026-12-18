// p16-ping のスターター: ICMP の組み立てと解析（src/icmp.c をこの形から書く）。
// make validate は、この版で単体テストが失敗することを確かめる。
//
// 書く順番の目安（HINTS.md）:
//   1. icmp_checksum（RFC 1071 の例で確かめる）
//   2. build_echo（組んだものを、欄を含めて計算すると 0 になるか）
//   3. parse_raw（IP のヘッダの長さは IHL から。id で自分の応答を選ぶ）
//   4. 誤りの ICMP（中に入っている自分の要求の seq）
#include "ping.h"

uint16_t icmp_checksum(const void *data, size_t len) {
  (void)data;
  (void)len;
  return 0;  // TODO
}

size_t build_echo(uint8_t *buf, size_t cap, uint16_t id, uint16_t seq, const struct timespec *sent, size_t datalen) {
  (void)buf, (void)cap, (void)id, (void)seq, (void)sent, (void)datalen;
  return 0;  // TODO
}

void parse_raw(const uint8_t *pkt, size_t len, uint16_t id, struct reply *out) {
  (void)pkt, (void)len, (void)id;
  out->kind = REPLY_IGNORE;  // TODO
}

void parse_dgram(const uint8_t *icmp, size_t len, struct reply *out) {
  (void)icmp, (void)len;
  out->kind = REPLY_IGNORE;  // TODO
}
