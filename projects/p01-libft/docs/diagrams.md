# Mermaid 図の一覧

<!-- c2mermaid.py で生成。直接編集しない -->

## 目次

- [mem.c](#memc)
  - [ft_memset (L17)](#ft_memset-l17)
  - [ft_memcpy (L36)](#ft_memcpy-l36)
  - [ft_memmove (L60)](#ft_memmove-l60)
  - [ft_memmove (L73)](#ft_memmove-l73)
  - [ft_memchr (L95)](#ft_memchr-l95)
  - [ft_memcmp (L114)](#ft_memcmp-l114)

## mem.c

### ft_memset (L17)

[mem.c#L17](../src/mem.c#L17)

s から n バイトを、c を unsigned char に変換した値で埋めて s を返す。

```mermaid
flowchart LR
  A["c (int)"] -->|"(unsigned char)c<br/>下位 8 ビットだけ"| B[v]
  B --> C{"i < n ?"}
  C -->|yes| D["p[i] = v; i++"] --> C
  C -->|no| E[return s]
```

### ft_memcpy (L36)

[mem.c#L36](../src/mem.c#L36)

src から dst へ n バイトを前から順に写す。重なりは考えない（呼び出し側の誤り）。 n == 0 ならポインタを読まない（テストは NULL, NULL, 0 を渡す）。

```mermaid
flowchart LR
  subgraph src
    s0[0] --- s1[1] --- s2["…"] --- sn["n−1"]
  end
  subgraph dst
    d0[0] --- d1[1] --- d2["…"] --- dn["n−1"]
  end
  s0 -->|1 回目| d0
  s1 -->|2 回目| d1
  sn -->|n 回目| dn
```

### ft_memmove (L60)

[mem.c#L60](../src/mem.c#L60)

重なってもよいコピー。dst が src より後ろで重なるときだけ、後ろから写す。 前から写すと、まだ読んでいない src の後半を先に上書きしてしまう。 位置の比較は uintptr_t で行う: 別々のオブジェクトを指すポインタどうしを < で比べるのは C では未定義動作なので、整数に変換して比べる（変換の結果は処理系定義だが、glibc・この環境では単純なアドレス）。

```mermaid
flowchart TD
  A[ft_memmove] --> B{"dst == src<br/>または n == 0 ?"}
  B -->|yes| R[return dst]
  B -->|no| C{"dst > src かつ<br/>dst < src + n ?<br/>（dst が後ろで重なる）"}
  C -->|yes| D["後ろから: i = n−1 … 0<br/>d[i] = s[i]"]
  C -->|no| E["前から: i = 0 … n−1<br/>d[i] = s[i]"]
  D --> R
  E --> R
```

### ft_memmove (L73)

[mem.c#L73](../src/mem.c#L73)

重なってもよいコピー。dst が src より後ろで重なるときだけ、後ろから写す。 前から写すと、まだ読んでいない src の後半を先に上書きしてしまう。 位置の比較は uintptr_t で行う: 別々のオブジェクトを指すポインタどうしを < で比べるのは C では未定義動作なので、整数に変換して比べる（変換の結果は処理系定義だが、glibc・この環境では単純なアドレス）。

```mermaid
flowchart LR
  subgraph mem["メモリ 0x100 … 0x105"]
    a["0x100<br/>s[0]"] --- b["0x101<br/>s[1]"] --- c["0x102<br/>s[2] = d[0]"] --- d["0x103<br/>s[3] = d[1]"] --- e["0x104<br/>d[2]"] --- f["0x105<br/>d[3]"]
  end
  note["前から写すと d[0]（= s[2]）を先に上書きし、<br/>3 回目に読む s[2] が壊れている → 後ろから写す"]
```

### ft_memchr (L95)

[mem.c#L95](../src/mem.c#L95)

s の先頭 n バイトから、(unsigned char)c と等しい最初のバイトを探す。なければ NULL。

```mermaid
flowchart TD
  A["v = (unsigned char)c"] --> B{"i < n ?"}
  B -->|no| N[return NULL]
  B -->|yes| C{"p[i] == v ?"}
  C -->|yes| F["return &p[i]<br/>（const を外して返す: 標準の memchr と同じ契約）"]
  C -->|no| D[i++] --> B
```

### ft_memcmp (L114)

[mem.c#L114](../src/mem.c#L114)

先頭 n バイトを unsigned char として比べ、最初に違うバイトの差を返す。全部同じなら 0。 差は int に格上げしてから引くので、0x00 と 0xFF の比較は −255（負）になる。

```mermaid
sequenceDiagram
  participant A as a[i]
  participant B as b[i]
  participant R as 戻り値
  loop i = 0 … n−1
    A->>R: 同じなら次へ
  end
  Note over A,B: 最初に違う i で
  A->>R: (int)a[i] − (int)b[i]（符号が大小を表す）
```
