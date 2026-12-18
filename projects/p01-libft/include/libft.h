// p01-libft: C 標準ライブラリの一部と、後の課題で使う補助関数。仕様は SUBJECT.md。
// このヘッダは変更しない（テストが依存する）。実装は src/ に書く。
#ifndef LIBFT_H
#define LIBFT_H

#include <stddef.h>

// ---- 文字の分類（引数は unsigned char の値か EOF。<ctype.h> と同じ結果を返す。ただし "C" ロケールのみ） ----
int ft_isalpha(int c);
int ft_isdigit(int c);
int ft_isalnum(int c);
int ft_isascii(int c);
int ft_isprint(int c);
int ft_toupper(int c);
int ft_tolower(int c);

// ---- メモリ（<string.h> と同じ契約） ----
void *ft_memset(void *s, int c, size_t n);
void ft_bzero(void *s, size_t n);
void *ft_memcpy(void *dst, const void *src, size_t n);   // 重なりは未定義（呼び出し側の誤り）
void *ft_memmove(void *dst, const void *src, size_t n);  // 重なってもよい
void *ft_memchr(const void *s, int c, size_t n);
int ft_memcmp(const void *a, const void *b, size_t n);   // 符号は memcmp と同じ（値そのものは問わない）

// ---- 文字列 ----
size_t ft_strlen(const char *s);
size_t ft_strlcpy(char *dst, const char *src, size_t size);  // BSD の strlcpy と同じ。戻り値は strlen(src)
size_t ft_strlcat(char *dst, const char *src, size_t size);  // BSD の strlcat と同じ
char *ft_strchr(const char *s, int c);
char *ft_strrchr(const char *s, int c);
int ft_strncmp(const char *a, const char *b, size_t n);      // 符号は strncmp と同じ
char *ft_strnstr(const char *hay, const char *needle, size_t len);  // BSD の strnstr と同じ
char *ft_strdup(const char *s);                              // malloc。失敗なら NULL

// ---- 変換と確保 ----
int ft_atoi(const char *s);       // 範囲内の入力では atoi と同じ。範囲外の結果は規定しない（atoi と同じく未定義）
char *ft_itoa(int n);             // INT_MIN を含むすべての int。malloc
void *ft_calloc(size_t nmemb, size_t size);  // nmemb * size があふれるなら NULL（malloc を呼ばない）

// ---- 文字列の生成（すべて malloc した新しい文字列を返す。失敗なら NULL。呼び出し側が free する） ----
char *ft_substr(const char *s, unsigned int start, size_t len);  // start が strlen(s) 以上なら "" を返す
char *ft_strjoin(const char *a, const char *b);
char *ft_strtrim(const char *s, const char *set);  // 両端から set に含まれる文字を取り除く
char **ft_split(const char *s, char c);            // c で区切った空でない部分の配列。末尾は NULL。失敗時は途中までの確保も解放する
char *ft_strmapi(const char *s, char (*f)(unsigned int, char));
void ft_striteri(char *s, void (*f)(unsigned int, char *));

// ---- fd への出力（write(2) だけを使う） ----
void ft_putchar_fd(char c, int fd);
void ft_putstr_fd(const char *s, int fd);
void ft_putendl_fd(const char *s, int fd);
void ft_putnbr_fd(int n, int fd);  // INT_MIN を含む

// ---- 単方向連結リスト ----
typedef struct s_list {
  void *content;
  struct s_list *next;
} t_list;

t_list *ft_lstnew(void *content);  // malloc。next は NULL
void ft_lstadd_front(t_list **lst, t_list *node);
int ft_lstsize(t_list *lst);
t_list *ft_lstlast(t_list *lst);
void ft_lstadd_back(t_list **lst, t_list *node);
void ft_lstdelone(t_list *node, void (*del)(void *));          // del で content を解放し、node を free
void ft_lstclear(t_list **lst, void (*del)(void *));           // 全ノードを解放し、*lst を NULL にする
void ft_lstiter(t_list *lst, void (*f)(void *));
t_list *ft_lstmap(t_list *lst, void *(*f)(void *), void (*del)(void *));  // 失敗時は作りかけのリストを del で解放して NULL

#endif
