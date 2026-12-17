// Rust の staticlib（librustlib.a）の関数を C から呼ぶ。宣言は手で書く（cbindgen などで生成もできる）。
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

size_t rl_count_byte(const uint8_t *p, size_t len, uint8_t b);
uint32_t rl_plain(uint32_t x);

int main(void) {
  const char *s = "mississippi";
  printf("count('s')=%zu plain(7)=%u\n", rl_count_byte((const uint8_t *)s, strlen(s), 's'),
         rl_plain(7));
  return 0;
}
