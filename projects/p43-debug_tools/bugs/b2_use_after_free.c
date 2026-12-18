// 不具合 2: 解放した箱を読む（解放後の使用、use-after-free）。調べる道具: ASan。
// -DFIXED で直した版になる。
#include <stdio.h>
#include <stdlib.h>

typedef struct node {
  int value;
  struct node *next;
} node;

static node *push(node *head, int value) {
  // 新しいノードを先頭に足す。
  node *n = malloc(sizeof *n);
  if (n == NULL) exit(1);
  n->value = value;
  n->next = head;
  return n;
}

static void free_all(node *head) {
  // 全ノードを解放する。例: 3 → 2 → 1 → NULL
#ifdef FIXED
  // 解放する前に次の番地を取っておく（p01 の ft_lstclear と同じ）。
  while (head != NULL) {
    node *next = head->next;
    free(head);
    head = next;
  }
#else
  // 不具合: free(head) の後で head->next を読む（for の 3 つ目の式は、本体の後に実行される）。
  //   head = 3 のノード → free → head->next を読む ← 返却済みの箱を読んでいる
  for (; head != NULL; head = head->next) free(head);
#endif
}

int main(void) {
  node *list = NULL;
  for (int i = 1; i <= 3; i++) list = push(list, i);
  printf("先頭 %d\n", list->value);
  free_all(list);
  return 0;
}
