// make validate 専用: libc に同じ関数があるものを libc で実装した「正しいはずの実装」。
// テストが正しい実装を誤りと判定しないこと（テスト自体の誤り）を確かめるために使う。
// 課題の解答ではない（課題では libc の関数を使えない。SUBJECT.md の「使える関数」）。
#define _DEFAULT_SOURCE
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "libft.h"

int ft_isalpha(int c) { return isalpha(c); }
int ft_isdigit(int c) { return isdigit(c); }
int ft_isalnum(int c) { return isalnum(c); }
int ft_isascii(int c) { return isascii(c); }
int ft_isprint(int c) { return isprint(c); }
int ft_toupper(int c) { return toupper(c); }
int ft_tolower(int c) { return tolower(c); }
void *ft_memset(void *s, int c, size_t n) { return memset(s, c, n); }
void ft_bzero(void *s, size_t n) { memset(s, 0, n); }
void *ft_memcpy(void *d, const void *s, size_t n) { return n ? memcpy(d, s, n) : d; }
void *ft_memmove(void *d, const void *s, size_t n) { return memmove(d, s, n); }
void *ft_memchr(const void *s, int c, size_t n) { return memchr(s, c, n); }
int ft_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
size_t ft_strlen(const char *s) { return strlen(s); }
size_t ft_strlcpy(char *d, const char *s, size_t n) { return strlcpy(d, s, n); }
size_t ft_strlcat(char *d, const char *s, size_t n) { return strlcat(d, s, n); }
char *ft_strchr(const char *s, int c) { return strchr(s, c); }
char *ft_strrchr(const char *s, int c) { return strrchr(s, c); }
int ft_strncmp(const char *a, const char *b, size_t n) { return strncmp(a, b, n); }
char *ft_strdup(const char *s) { return strdup(s); }
int ft_atoi(const char *s) { return atoi(s); }
