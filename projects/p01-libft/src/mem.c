// p01-libft: メモリの関数。契約は include/libft.h、仕様は SUBJECT.md。
//
// 図は VS Code 拡張 Mermaid Islands（primenumber.mermaid-islands）の書き方で書く:
// 行コメントの `// mermaid` 〜 `// end-mermaid` の間が、エディタ上でコメントの上に図として表示される。
// 拡張は C では `//` しか認識しない（/* */ の中は描画されない）。
// 同じ図は make diagrams（tools/c2mermaid）で docs/diagrams.md にもまとまる。
//
// どの関数も void * を unsigned char * として 1 バイトずつ扱う。
// unsigned char は値の表現にパディングビットがなく、どんなオブジェクトのバイトも読み書きしてよい型（C17 6.2.6.1）。
// 符号付きの char で比べると、0x80 以上のバイトが負の値になり、memcmp の符号が逆になる（SUBJECT.md の問い 3）。
#include <stdint.h>

#include "libft.h"

// @brief s から n バイトを、c を unsigned char に変換した値で埋めて s を返す。
//
// mermaid
// flowchart LR
//   A["c (int)"] -->|"(unsigned char)c<br/>下位 8 ビットだけ"| B[v]
//   B --> C{"i < n ?"}
//   C -->|yes| D["p[i] = v; i++"] --> C
//   C -->|no| E[return s]
// end-mermaid
void *ft_memset(void *s, int c, size_t n) {
  unsigned char *p = s;
  unsigned char v = (unsigned char)c;
  for (size_t i = 0; i < n; i++) p[i] = v;
  return s;
}

void ft_bzero(void *s, size_t n) { ft_memset(s, 0, n); }

// @brief src から dst へ n バイトを前から順に写す。重なりは考えない（呼び出し側の誤り）。
// n == 0 ならポインタを読まない（テストは NULL, NULL, 0 を渡す）。
//
// mermaid
// flowchart LR
//   subgraph src
//     s0[0] --- s1[1] --- s2["…"] --- sn["n−1"]
//   end
//   subgraph dst
//     d0[0] --- d1[1] --- d2["…"] --- dn["n−1"]
//   end
//   s0 -->|1 回目| d0
//   s1 -->|2 回目| d1
//   sn -->|n 回目| dn
// end-mermaid
void *ft_memcpy(void *dst, const void *src, size_t n) {
  unsigned char *d = dst;
  const unsigned char *s = src;
  for (size_t i = 0; i < n; i++) d[i] = s[i];
  return dst;
}

// @brief 重なってもよいコピー。dst が src より後ろで重なるときだけ、後ろから写す。
// 前から写すと、まだ読んでいない src の後半を先に上書きしてしまう。
// 位置の比較は uintptr_t で行う: 別々のオブジェクトを指すポインタどうしを < で比べるのは
// C では未定義動作なので、整数に変換して比べる（変換の結果は処理系定義だが、glibc・この環境では単純なアドレス）。
//
// mermaid
// flowchart TD
//   A[ft_memmove] --> B{"dst == src<br/>または n == 0 ?"}
//   B -->|yes| R[return dst]
//   B -->|no| C{"dst > src かつ<br/>dst < src + n ?<br/>（dst が後ろで重なる）"}
//   C -->|yes| D["後ろから: i = n−1 … 0<br/>d[i] = s[i]"]
//   C -->|no| E["前から: i = 0 … n−1<br/>d[i] = s[i]"]
//   D --> R
//   E --> R
// end-mermaid
//
// 重なりの例（src = 0x100、dst = 0x102、n = 4）:
//
// mermaid
// flowchart LR
//   subgraph mem["メモリ 0x100 … 0x105"]
//     a["0x100<br/>s[0]"] --- b["0x101<br/>s[1]"] --- c["0x102<br/>s[2] = d[0]"] --- d["0x103<br/>s[3] = d[1]"] --- e["0x104<br/>d[2]"] --- f["0x105<br/>d[3]"]
//   end
//   note["前から写すと d[0]（= s[2]）を先に上書きし、<br/>3 回目に読む s[2] が壊れている → 後ろから写す"]
// end-mermaid
void *ft_memmove(void *dst, const void *src, size_t n) {
  unsigned char *d = dst;
  const unsigned char *s = src;
  uintptr_t di = (uintptr_t)dst, si = (uintptr_t)src;
  if (d == s || n == 0) return dst;
  if (di > si && di < si + n) {
    for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];  // size_t は負にならないので i − 1 で添字を作る
  } else {
    for (size_t i = 0; i < n; i++) d[i] = s[i];
  }
  return dst;
}

// @brief s の先頭 n バイトから、(unsigned char)c と等しい最初のバイトを探す。なければ NULL。
//
// mermaid
// flowchart TD
//   A["v = (unsigned char)c"] --> B{"i < n ?"}
//   B -->|no| N[return NULL]
//   B -->|yes| C{"p[i] == v ?"}
//   C -->|yes| F["return &p[i]<br/>（const を外して返す: 標準の memchr と同じ契約）"]
//   C -->|no| D[i++] --> B
// end-mermaid
void *ft_memchr(const void *s, int c, size_t n) {
  const unsigned char *p = s;
  unsigned char v = (unsigned char)c;
  for (size_t i = 0; i < n; i++)
    if (p[i] == v) return (void *)(uintptr_t)(p + i);  // 標準の memchr と同じく const を外す（uintptr_t を経由して警告を避ける）
  return NULL;
}

// @brief 先頭 n バイトを unsigned char として比べ、最初に違うバイトの差を返す。全部同じなら 0。
// 差は int に格上げしてから引くので、0x00 と 0xFF の比較は −255（負）になる。
//
// mermaid
// sequenceDiagram
//   participant A as a[i]
//   participant B as b[i]
//   participant R as 戻り値
//   loop i = 0 … n−1
//     A->>R: 同じなら次へ
//   end
//   Note over A,B: 最初に違う i で
//   A->>R: (int)a[i] − (int)b[i]（符号が大小を表す）
// end-mermaid
int ft_memcmp(const void *a, const void *b, size_t n) {
  const unsigned char *x = a, *y = b;
  for (size_t i = 0; i < n; i++)
    if (x[i] != y[i]) return (int)x[i] - (int)y[i];
  return 0;
}
