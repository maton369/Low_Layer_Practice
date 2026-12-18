const char *s1 = "/* ```mermaid\nflowchart TD\n A-->B\n``` */";
const char *s2 = "// @mermaid";
char c = '/';
char q = '"';  // 文字リテラルの中の " で文字列の状態にならないこと
const char *s3 = "escaped \" /* still string */";

/* ```mermaid
 * flowchart TD
 *   real --> diagram
 * ```
 */
typedef struct {
  int x;
} point_t;
