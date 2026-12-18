int before;

// @brief 行コメントの図
// ```mermaid
// graph LR
//   P --> Q
//     Q --> R
// ```
static inline int line_func(int x) { return x; }

int a; // ```mermaid  ← コードの後ろの行コメントは図の対象にしない（行頭からのコメントだけ）
