/*
 * ```mermaid
 * flowchart TD
 *   A --> B
 */
void broken(void);

/**
 * @mermaid
 * flowchart TD
 *   C --> D
 */
void also_broken(void);

/*
 * ```mermaid
 * flowchart TD
 *   ok --> fine
 * ```
 */
void good(void);
