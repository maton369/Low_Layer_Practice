#ifndef DOXYGEN_H
#define DOXYGEN_H

/**
 * @mermaid
 * sequenceDiagram
 *   CPU->>IDT: 割り込み
 *   IDT-->>CPU: ハンドラ
 * @endmermaid
 */
struct idt_entry {
  int vector;
};

/*!
 * \mermaid
 * flowchart LR
 *   X --> Y
 * \endmermaid
 */
#define IRQ_BASE 32

#endif
