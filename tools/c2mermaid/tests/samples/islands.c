// @brief Mermaid Islands（VS Code 拡張）の書き方
// mermaid
// graph LR
//     A[Start] --> B{x > y}
//     B -->|Yes| C[x]
// end-mermaid
int max(int x, int y) {
  return (x > y) ? x : y;
}

// mermaid
// graph TD
//   unclosed --> island
int after_unclosed(void);
