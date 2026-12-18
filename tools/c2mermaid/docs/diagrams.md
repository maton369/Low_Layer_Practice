# Mermaid 図の一覧

<!-- c2mermaid.py で生成。直接編集しない -->

## 目次

- [fence.c](#fencec)
  - [page_fault_handler (L6)](#page_fault_handler-l6)
- [indent.c](#indentc)
  - [schedule (L2)](#schedule-l2)
- [islands.c](#islandsc)
  - [max (L2)](#max-l2)
- [linecomment.c](#linecommentc)
  - [line_func (L4)](#line_func-l4)
- [notitle.c](#notitlec)
  - [notitle.c:3 (L3)](#notitlec3-l3)
- [strlit.c](#strlitc)
  - [point_t (L7)](#point_t-l7)
- [sub/doxygen.h](#subdoxygenh)
  - [idt_entry (L5)](#idt_entry-l5)
  - [IRQ_BASE (L16)](#irq_base-l16)
- [unclosed.c](#unclosedc)
  - [good (L16)](#good-l16)

## fence.c

### page_fault_handler (L6)

[fence.c#L6](../tests/samples/fence.c#L6)

ページフォルト処理 例外を受けて、ページの有無で分岐する。

```mermaid
flowchart TD
  A[例外発生] --> B{ページ存在?}
  B -->|yes| C[復帰]
```

## indent.c

### schedule (L2)

[indent.c#L2](../tests/samples/indent.c#L2)

```mermaid
flowchart TD
  subgraph kernel
    A --> B
      B --> C
  end
```

## islands.c

### max (L2)

[islands.c#L2](../tests/samples/islands.c#L2)

Mermaid Islands（VS Code 拡張）の書き方

```mermaid
graph LR
    A[Start] --> B{x > y}
    B -->|Yes| C[x]
```

## linecomment.c

### line_func (L4)

[linecomment.c#L4](../tests/samples/linecomment.c#L4)

行コメントの図

```mermaid
graph LR
  P --> Q
    Q --> R
```

## notitle.c

### notitle.c:3 (L3)

[notitle.c#L3](../tests/samples/notitle.c#L3)

```mermaid
pie
  "a" : 1
```

## strlit.c

### point_t (L7)

[strlit.c#L7](../tests/samples/strlit.c#L7)

```mermaid
flowchart TD
  real --> diagram
```

## sub/doxygen.h

### idt_entry (L5)

[sub/doxygen.h#L5](../tests/samples/sub/doxygen.h#L5)

```mermaid
sequenceDiagram
  CPU->>IDT: 割り込み
  IDT-->>CPU: ハンドラ
```

### IRQ_BASE (L16)

[sub/doxygen.h#L16](../tests/samples/sub/doxygen.h#L16)

```mermaid
flowchart LR
  X --> Y
```

## unclosed.c

### good (L16)

[unclosed.c#L16](../tests/samples/unclosed.c#L16)

```mermaid
flowchart TD
  ok --> fine
```
