// 読む順番 7/7（全体の順番と依存の図は docs/memory_basics.md の「読む順番」）
//   前に読む: src/put.c
//   次に読む: なし（p01 はここで終わり。次の課題は p02-ft_printf）
//   このファイルが使う: なし（ほかのファイルの関数を呼ばない）
//   このファイルを使う: なし（ライブラリの中では呼ばれない）
//
// p01-libft: 単方向連結リスト。契約は include/libft.h、仕様は SUBJECT.md。
//
// t_list（include/libft.h で定義）
//
//   typedef struct s_list {
//     void *content;
//     struct s_list *next;
//   } t_list;
//
//   struct（構造体）は、いくつかの箱を決まった順に並べて 1 つにまとめた型。t_list は 2 つの番地をまとめたもの。
//     content: 中身の番地。void * なので、何を指すかをリストは知らない（int でも文字列でもよい）
//     next:    次のノードの番地。型は struct s_list *（自分と同じ型を指す）。最後のノードは NULL
//   typedef は、struct s_list に t_list という短い名前を付ける書き方。
//   「struct s_list」と書く代わりに「t_list」と書ける。next の宣言で struct s_list と書いているのは、
//   その時点ではまだ t_list という名前ができていないため。
//
//   1 つのノードの箱（この環境で実行して確かめた値: sizeof(t_list) = 16、content は先頭から 0 バイト目、next は 8 バイト目）
//
//     番地   010                 018
//           +-------------------+-------------------+
//           |  content          |  next             |
//           +-------------------+-------------------+
//            <--- 8 バイト --->  <--- 8 バイト --->
//            <------- t_list 1 つ = 16 バイト ------->
//
//   node が t_list * のとき、node->content は「node の番地 + 0 の箱」、node->next は「node の番地 + 8 の箱」。
//   -> は「ポインタが指す構造体の、この欄」を表す演算子で、(*node).next と同じ意味。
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
//
//   呼び出し側の head（番地 900）  | 1a0 |
//   lst（t_list **）              | 900 |   ← head の箱の番地。*lst は head の箱そのもの
//
// 以下の行ごとのコメントの番地（1a0・3c0・250・5e0・900）は説明用の例。
#include <stdlib.h>

#include "libft.h"

t_list *ft_lstnew(void *content) {
  // content を指す新しいノード。next は NULL。malloc が失敗したら NULL。

  // 16 バイト（sizeof *node = t_list 1 つ分）の箱を malloc に頼む。返るのは箱の先頭の番地（例: 1a0）。
  //   node = 1a0     | ?（content） | ?（next） |    ← 中身はまだ決まっていない
  t_list *node = malloc(sizeof *node);

  // 確保できなかったら NULL を返す（node の箱に書いてはいけない）。
  if (node == NULL) return NULL;

  // 1a0 + 0 の箱（content の欄）に、引数の番地を書く。
  //   node = 1a0     | content の番地 | ? |
  node->content = content;

  // 1a0 + 8 の箱（next の欄）に NULL を書く。まだどのノードにもつながっていない。
  //   node = 1a0     | content の番地 | NULL |
  node->next = NULL;

  // 新しいノードの番地 1a0 を返す。
  return node;
}

void ft_lstadd_front(t_list **lst, t_list *node) {
  // node を先頭に入れる。
  //
  //   前    head: 1a0 ---> [1a0] ---> [3c0] ---> NULL
  //   後    head: 5e0 ---> [5e0] ---> [1a0] ---> [3c0] ---> NULL
  //
  // 2 行の順を逆にすると、元の先頭 1a0 の番地を失い、リストの残りをたどれなくなる。

  // 新しいノード（5e0）の next に、今の先頭の番地（*lst = head の中身 = 1a0）を書く。
  //   node: [5e0 | next = 1a0] ---> [1a0] ---> [3c0] ---> NULL
  //   head: 1a0（まだ変わっていない）
  node->next = *lst;

  // head の箱（*lst）に、新しいノードの番地 5e0 を書く。lst が head の番地なので、呼び出し側の head が変わる。
  //   head: 5e0 ---> [5e0] ---> [1a0] ---> [3c0] ---> NULL
  *lst = node;
}

int ft_lstsize(t_list *lst) {
  // ノードの数。next をたどって NULL に着くまで数える。

  // 数えた数を入れる箱。
  int count = 0;

  // lst を next でたどりながら、NULL に着くまで 1 つずつ数える。lst は引数のコピーなので、呼び出し側の head は変わらない。
  //   lst = 1a0   count = 1 → lst = 1a0->next = 3c0
  //   lst = 3c0   count = 2 → lst = 3c0->next = 250
  //   lst = 250   count = 3 → lst = 250->next = NULL
  //   lst = NULL  止まる
  for (; lst != NULL; lst = lst->next) count++;

  // 3 を返す。
  return count;
}

t_list *ft_lstlast(t_list *lst) {
  // 最後のノード（next が NULL のもの）。空のリストなら NULL。

  // 空のリスト（先頭が NULL）なら、最後のノードもない。lst->next を読む前に確かめる（NULL の先は読めない）。
  if (lst == NULL) return NULL;

  // 次がある間、次へ進む。
  //   lst = 1a0   next = 3c0（NULL でない）→ lst = 3c0
  //   lst = 3c0   next = 250（NULL でない）→ lst = 250
  //   lst = 250   next = NULL → 止まる
  while (lst->next != NULL) lst = lst->next;

  // 250 を返す。
  return lst;
}

void ft_lstadd_back(t_list **lst, t_list *node) {
  // node を最後に入れる。空のリスト（*lst == NULL）なら node が先頭になる。
  //
  //   前    head ---> [1a0] ---> [3c0] ---> NULL
  //   後    head ---> [1a0] ---> [3c0] ---> [node] ---> NULL     最後のノードの next を node に書き換える

  // 空のリストなら、最後のノードがないので、head の箱に node の番地を直接書く。
  //   前    head: NULL
  //   後    head: node ---> [node] ---> NULL
  if (*lst == NULL) {
    *lst = node;
    return;
  }

  // 最後のノード（3c0）を探し、その next の欄に node の番地を書く。head は変わらない。
  //   [3c0 | next = NULL]  →  [3c0 | next = node]
  ft_lstlast(*lst)->next = node;
}

void ft_lstdelone(t_list *node, void (*del)(void *)) {
  // node の content を del で解放し、node 自身を free する。node->next の先には触らない。
  // del は関数の番地（関数ポインタ）。content を何で確保したかは呼び出し側しか知らないので、解放の方法をもらう。

  // NULL には何もしない。
  if (node == NULL) return;

  // 先に content が指す中身を del で解放する。node の箱はまだ使えるので node->content を読める。
  //   node: [1a0 | content = 700 | next = 3c0]     700 の中身を del で解放
  del(node->content);

  // node の 16 バイトの箱を返す。これ以後、1a0 の箱は読み書きしてはいけない。
  // 順番を逆にすると、free した箱から content を読むことになる（解放後の使用）。
  free(node);
}

void ft_lstclear(t_list **lst, void (*del)(void *)) {
  // すべてのノードを解放し、呼び出し側の head を NULL にする。
  //
  // free したノードの箱はもう読んではいけない（解放後の使用、use-after-free）。
  // そのため、free する前に next を別の変数に取っておく。

  // 先頭から始める。current = head の中身 = 1a0
  t_list *current = *lst;

  // ノードがある間、1 つずつ解放する。
  //   current = 1a0   next = 3c0 を覚える → 1a0 を解放 → current = 3c0
  //   current = 3c0   next = 250 を覚える → 3c0 を解放 → current = 250
  //   current = 250   next = NULL を覚える → 250 を解放 → current = NULL
  //   current = NULL  止まる
  while (current != NULL) {
    // 解放する前に、次のノードの番地を別の箱に取っておく。
    t_list *next = current->next;

    // current のノードを解放する。current の箱（例: 1a0）はもう読めない。
    ft_lstdelone(current, del);

    // 取っておいた番地へ進む（解放した箱の next は読まない）。
    current = next;
  }

  // 呼び出し側の head の箱に NULL を書く。head はもう返却した 1a0 を指さない。
  //   head: NULL
  *lst = NULL;
}

void ft_lstiter(t_list *lst, void (*f)(void *)) {
  // 各ノードの content に f を当てる。リストの形は変えない。

  // 先頭から NULL まで、各ノードの content の番地を f に渡す。
  //   lst = 1a0   f(1a0->content)   → lst = 3c0
  //   lst = 3c0   f(3c0->content)   → lst = 250
  //   lst = 250   f(250->content)   → lst = NULL で止まる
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

  // 新しいリストの先頭。まだ空。
  t_list *head = NULL;

  // 次のノードの番地を書き込む箱の番地。最初は head の箱、ノードを足した後は「最後のノードの next の箱」。
  // これがあると、最後のノードを毎回探さずに、後ろへつなげられる。
  //   tail = &head          head: NULL
  t_list **tail = &head;

  // 元のリストを先頭から 1 つずつ見る。
  for (; lst != NULL; lst = lst->next) {
    // 元の content に f を当てて、新しい中身を作る。元の 0 → 新しい 0'
    void *content = f(lst->content);

    // f が失敗した（元の 3 のとき）。ここまでに作った 0'・1'・2' を全部解放して NULL を返す。
    if (content == NULL) {
      ft_lstclear(&head, del);
      return NULL;
    }

    // 新しい中身を持つノードを作る。
    t_list *node = ft_lstnew(content);

    // ノードの確保に失敗した。content はまだリストに入っていないので、ft_lstclear では解放されない。別に del で解放する。
    if (node == NULL) {
      del(content);
      ft_lstclear(&head, del);
      return NULL;
    }

    // tail が指す箱に、新しいノードの番地を書く。
    //   1 回目: tail = &head          → head = [0']
    //   2 回目: tail = &(0' の next)   → 0' の next = [1']
    *tail = node;

    // 次に書き込む箱を、今足したノードの next の箱にする。
    //   1 回目の後: tail = &(0' の next)
    tail = &node->next;
  }

  // 全部作れたら、新しいリストの先頭を返す。最後のノードの next は ft_lstnew で NULL になっている。
  return head;
}
