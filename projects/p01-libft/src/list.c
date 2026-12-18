// p01-libft の実装。契約は include/libft.h、仕様は SUBJECT.md。
// スターター: すべて空の定義。ここを実装する。
#include "libft.h"

t_list *ft_lstnew(void *content) {
  (void)content;
  return NULL;
}

void ft_lstadd_front(t_list **lst, t_list *node) {
  (void)lst;
  (void)node;
}

int ft_lstsize(t_list *lst) {
  (void)lst;
  return 0;
}

t_list *ft_lstlast(t_list *lst) {
  (void)lst;
  return NULL;
}

void ft_lstadd_back(t_list **lst, t_list *node) {
  (void)lst;
  (void)node;
}

void ft_lstdelone(t_list *node, void (*del)(void *)) {
  (void)node;
  (void)del;
}

void ft_lstclear(t_list **lst, void (*del)(void *)) {
  (void)lst;
  (void)del;
}

void ft_lstiter(t_list *lst, void (*f)(void *)) {
  (void)lst;
  (void)f;
}

t_list *ft_lstmap(t_list *lst, void *(*f)(void *), void (*del)(void *)) {
  (void)lst;
  (void)f;
  (void)del;
  return NULL;
}
