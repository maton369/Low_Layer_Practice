// 読む順番 7/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/put.c
//   次に読む: なし（p01 はここで終わり。次の課題は p02-ft_printf）
//   このファイルが使う: なし（ほかのファイルの関数を呼ばない）
//   このファイルを使う: なし（ライブラリの中では呼ばれない）
//
// p01-libft: 単方向連結リスト。契約は include/libft.h、仕様は SUBJECT.md。
//
// ノード（t_list）は malloc した 16 バイトの箱で、2 つの番地を持つ。
//   content: 中身の番地（何を指すかはリストは知らない。int でも文字列でもよい）
//   next:    次のノードの番地。最後のノードは NULL
//
// 配列と違い、ノードはメモリの離れた場所にある。順番は next の番地だけでつながっている。
//
//   head（呼び出し側の変数）
//   +-----+       ノード 1a0              ノード 3c0              ノード 250
//   | 1a0-+-----> +---------+-----+       +---------+-----+       +---------+------+
//   +-----+       | content | 3c0-+-----> | content | 250-+-----> | content | NULL |
//                 +---------+-----+       +---------+-----+       +---------+------+
//                      |                       |                       |
//                      v                       v                       v
//                     10                      20                      30   （content が指す中身）
//
// t_list **lst を受け取る関数は、呼び出し側の変数 head の番地（&head）をもらう。
// head の箱そのものを書き換えられるので、先頭が変わる追加や、全部消した後の NULL を呼び出し側に返せる。
// t_list *lst（head の値のコピー）だけでは、関数の中で変えても呼び出し側の head は変わらない。
#include <stdlib.h>

#include "libft.h"

t_list *ft_lstnew(void *content) {
  // content を指す新しいノード。next は NULL。malloc が失敗したら NULL。
  t_list *node = malloc(sizeof *node);
  if (node == NULL) return NULL;
  node->content = content;
  node->next = NULL;
  return node;
}

void ft_lstadd_front(t_list **lst, t_list *node) {
  // node を先頭に入れる。
  //
  //   前    head: 1a0 ---> [1a0] ---> [3c0] ---> NULL
  //   1     node->next = *lst（= 1a0）               node: [5e0] ---> [1a0]
  //   2     *lst = node（head の箱に 5e0 を書く）
  //   後    head: 5e0 ---> [5e0] ---> [1a0] ---> [3c0] ---> NULL
  //
  // 1 と 2 の順を逆にすると、元の先頭 1a0 の番地を失い、リストの残りをたどれなくなる。
  node->next = *lst;
  *lst = node;
}

int ft_lstsize(t_list *lst) {
  // ノードの数。next をたどって NULL に着くまで数える。
  int n = 0;
  for (; lst != NULL; lst = lst->next) n++;
  return n;
}

t_list *ft_lstlast(t_list *lst) {
  // 最後のノード（next が NULL のもの）。空のリストなら NULL。
  if (lst == NULL) return NULL;
  while (lst->next != NULL) lst = lst->next;
  return lst;
}

void ft_lstadd_back(t_list **lst, t_list *node) {
  // node を最後に入れる。空のリスト（*lst == NULL）なら node が先頭になる。
  //
  //   前    head ---> [1a0] ---> [3c0] ---> NULL
  //   後    head ---> [1a0] ---> [3c0] ---> [node] ---> NULL     最後のノードの next を node に書き換える
  if (*lst == NULL) {
    *lst = node;
    return;
  }
  ft_lstlast(*lst)->next = node;
}

void ft_lstdelone(t_list *node, void (*del)(void *)) {
  // node の content を del で解放し、node 自身を free する。node->next の先には触らない。
  if (node == NULL) return;
  del(node->content);
  free(node);
}

void ft_lstclear(t_list **lst, void (*del)(void *)) {
  // すべてのノードを解放し、呼び出し側の head を NULL にする。
  //
  // free したノードの箱はもう読んではいけない（解放後の使用、use-after-free）。
  // そのため、free する前に next を別の変数に取っておく。
  //
  //   current ---> [1a0 | next = 3c0]   1. next = current->next（3c0 を覚える）
  //                                     2. ft_lstdelone(current)（1a0 の箱は返却済み。もう読まない）
  //   current ---> [3c0 | next = 250]   3. current = next（覚えた 3c0 へ進む）
  t_list *current = *lst;
  while (current != NULL) {
    t_list *next = current->next;
    ft_lstdelone(current, del);
    current = next;
  }
  *lst = NULL;
}

void ft_lstiter(t_list *lst, void (*f)(void *)) {
  // 各ノードの content に f を当てる。リストの形は変えない。
  for (; lst != NULL; lst = lst->next) f(lst->content);
}

t_list *ft_lstmap(t_list *lst, void *(*f)(void *), void (*del)(void *)) {
  // 各 content に f を当てた結果で、新しいリストを作る。元のリストは変えない。
  // f が NULL を返すか、ノードの malloc が失敗したら、作りかけのリストを del で解放して NULL を返す。
  //
  // 例: 元 0 → 1 → 2 → 3 → 4、f が 3 のときだけ失敗する（テストの dup_int_or_fail）
  //
  //   元     [0] ---> [1] ---> [2] ---> [3] ---> [4]
  //   新     [0'] --> [1'] --> [2']     f(3) が NULL → 失敗
  //   解放   0'・1'・2' の content を del、ノードを free（3 回の del）。元のリストはそのまま
  //
  // f は成功したのにノードの malloc が失敗したときは、f が作った content もリストに入っていないので、
  // 別に del で解放する（そうしないとリークする）。
  t_list *head = NULL;
  t_list **tail = &head;  // 次のノードを書き込む箱の番地（最初は head、その後は最後のノードの next）
  for (; lst != NULL; lst = lst->next) {
    void *content = f(lst->content);
    if (content == NULL) {
      ft_lstclear(&head, del);
      return NULL;
    }
    t_list *node = ft_lstnew(content);
    if (node == NULL) {
      del(content);
      ft_lstclear(&head, del);
      return NULL;
    }
    *tail = node;
    tail = &node->next;
  }
  return head;
}
