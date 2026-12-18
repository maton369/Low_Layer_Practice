#include <stdint.h>

/**
 * @brief ページフォルト処理
 * 例外を受けて、ページの有無で分岐する。
 * ```mermaid
 * flowchart TD
 *   A[例外発生] --> B{ページ存在?}
 *   B -->|yes| C[復帰]
 * ```
 */
void page_fault_handler(uint64_t addr);
