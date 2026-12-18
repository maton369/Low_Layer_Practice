// ft_strlen をもう 1 つ定義する（libft の str.o と重なる）。「multiple definition」のエラーを再現するため。
#include <stddef.h>

size_t ft_strlen(const char *s) {
  size_t len = 0;
  while (s[len] != '\0') len++;
  return len;
}
