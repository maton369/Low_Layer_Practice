# 可変長引数の入門（p02-ft_printf を読む前に）

`ft_printf("n=%5d!", 42)` は、呼ぶたびに引数の数も型も違います。関数の宣言 `int ft_printf(const char *fmt, ...)` の `...` の部分です。この資料は、その引数がどこに置かれ、関数の中からどう取り出されるかを、実際に表示した値で説明します。

実行例のプログラムは [`examples/varargs.c`](../examples/varargs.c) です。

```sh
docker compose run --rm lab bash -c 'cd projects/p02-ft_printf && make -s examples && ./build/varargs'
```

## 読む順番

```
  0 docs/varargs_basics.md（この資料）
  1 src/ft_printf_int.h   内部の型（t_out・t_spec）    使う: なし
  2 src/out.c             出力をためて write する      使う: p01-libft
  3 src/spec.c            "%-08.3x" を読む             使う: p01-libft
  4 src/conv.c            値を文字にする               使う: out.c、p01-libft
  5 src/ft_printf.c       全体の流れ                   使う: out.c、spec.c、conv.c
```

各ファイルの先頭に、前と次のファイル、使う関数と使われる関数を書いています。p01-libft の関数（`ft_strlen` など）は `../p01-libft/src/` にあります。

## 1. 引数は、まずレジスタに置かれる

関数を呼ぶとき、引数は CPU のレジスタ（CPU の中にある、名前の付いた小さな箱）で渡されます。この環境（AArch64 の Linux）の決まり（呼び出し規約、00-3）では、整数と番地の引数は先頭から 8 個までが `x0`〜`x7` に入り、9 個目からはスタック（メモリ）に置かれます。

`demo("9 個の int", 1, 2, 3, 4, 5, 6, 7, 8, 9)` なら、こう置かれます。

```
  レジスタ   x0      x1  x2  x3  x4  x5  x6  x7
  中身       fmt     1   2   3   4   5   6   7

  スタック   番地 …7d0   …7d8
  中身       8           9
```

`...` の関数でも、呼ぶ側の置き方は同じです。違うのは受け取る側で、関数は引数がいくつあるかを知りません。`ft_printf` は、書式 `fmt` の中の `%` の数と種類を見て、「次は int を 1 つ取り出す」と決めます。

## 2. va_list は「次に取り出す場所」を覚える

`<stdarg.h>` の 4 つで、引数を前から 1 つずつ取り出します。

| 書き方 | すること |
|---|---|
| `va_list ap;` | 「次に取り出す場所」を覚える変数を作る |
| `va_start(ap, fmt);` | `fmt` の次の引数から取り出せるように `ap` を設定する |
| `va_arg(ap, int)` | 次の引数を `int` として取り出し、`ap` を次へ進める |
| `va_end(ap);` | 取り出しを終える（`va_start` と必ず組にする） |

この環境の `va_list` は 32 バイトの構造体でした（`sizeof(va_list) = 32`）。中の欄（`__gr_offs` と `__stack`）を `va_arg` のたびに表示すると、こうなりました。

```
  va_start の直後        __gr_offs =  -56  __stack = 0xfffff32ea7d0
  1 個目（1）を取り出した後  -48                    …7d0
  2 個目（2）               -40
  3 個目（3）               -32
  4 個目（4）               -24
  5 個目（5）               -16
  6 個目（6）                -8
  7 個目（7）                 0                    …7d0
  8 個目（8）                 0                    …7d8   ← ここからスタックを読む
  9 個目（9）                 0                    …7e0
```

この値から読み取れること（観察からの解釈）:

- `va_start` は、`x1`〜`x7` の 7 個（7 × 8 = 56 バイト）の値をメモリの保存場所に写し、`__gr_offs = -56` で「保存場所の終わりから 56 バイト前が、次に読む場所」と覚えます。
- `va_arg(ap, int)` のたびに 8 バイト進みます（`int` は 4 バイトですが、レジスタ 1 本は 8 バイト）。
- `__gr_offs` が 0 になったら、レジスタで渡った分は終わりです。そこからは `__stack` の番地（スタック）を 8 バイトずつ読みます。

```
  レジスタの保存場所（va_start が作る）                 スタック（呼ぶ側が置いた）
  +----+----+----+----+----+----+----+                 +----+----+
  | x1 | x2 | x3 | x4 | x5 | x6 | x7 |                 | 8  | 9  |
  +----+----+----+----+----+----+----+                 +----+----+
    ^ -56 から 8 ずつ進む ------------> 0 で終わり       ^ __stack から 8 ずつ進む
```

欄の名前（`__gr_offs` など）はこの環境の `va_list` の中身で、ほかの CPU（x86-64 など）では形が違います。そのため解答の `src/` では中身を直接読まず、`va_arg` だけを使います。

## 3. 既定の実引数の格上げ: char は int になって渡る

`...` の部分に渡した値は、小さい型が大きい型に直されてから渡されます（既定の実引数の格上げ、default argument promotions）。

| 渡した型 | 実際に渡る型 |
|---|---|
| `char`、`short`（とその unsigned） | `int` |
| `float` | `double` |

そのため `%c` の文字は `va_arg(ap, int)` で取り出し、それを 1 バイトにします（`src/conv.c` の `conv_char`）。`va_arg(ap, char)` と書くと、渡された型（`int`）と違う型で取り出すことになり、未定義動作です（SUBJECT.md の問い 1）。

## 4. va_arg は型を確かめない

`va_arg` は、書いた型の大きさの分だけ読んで進むだけで、本当にその型の値が渡されたかは確かめません。`ft_printf("%d", "abc")` のように書式と引数が合わないと、番地を int として読んでしまいます。

`include/ft_printf.h` の宣言にある `__attribute__((format(printf, 1, 2)))` は、コンパイラ（GCC・Clang）にこの関数が printf と同じ書式を取ると教えるものです。書式と引数の型が合わない呼び出しを、コンパイルのときに警告してくれます。

## 5. va_list を別の関数に渡すときは番地で

`ft_printf` は、値の取り出しを `convert`（`src/conv.c`）に任せています。このとき `va_list` そのもの（値）ではなく、番地（`&ap`）を渡しています。

- `va_list` を値で渡して、呼んだ先で `va_arg` すると、呼び出し側の `ap` はその後使えなくなる、と規格で決まっています（C17 7.16）。
- 番地で渡せば、呼んだ先で進めた位置が、呼び出し側の `ap` にそのまま残ります。次の `%` の変換で、続きから取り出せます。

## 6. 観測の実演（strace で write の回数を見る）

`ft_printf` と標準の `printf` を 3 回ずつ呼ぶプログラム（[`examples/writes.c`](../examples/writes.c)）を、strace（プログラムが呼んだシステムコールを表示する道具）で動かしました。出力は pipe（`| cat`）に流しています。

```sh
docker compose run --rm lab bash projects/p02-ft_printf/examples/run_observe.sh
```

```
write(1, "ft_printf 1: 1\n", 15)        = 15
write(1, "ft_printf 2: two\n", 17)      = 17
write(1, "ft_printf 3: ff\n", 16)       = 16
write(1, "printf 1: 1\nprintf 2: two\nprintf"..., 39) = 39    ← printf の 3 回分が 1 回にまとまった
```

- `ft_printf` は、1 回の呼び出しの終わりに `out_finish` で書き出すので、呼び出しごとに 1 回の write です【観測】。
- 標準の `printf` は stdio のバッファにため、出力先が端末でないとき（pipe・ファイル）は、バッファが一杯になるかプログラムが終わるまで書きません（全バッファ）。端末のときは改行ごとに書きます（行バッファ）【環境（glibc の stdio。C の規格は「端末なら行バッファにしてよい」程度しか決めていない）】。`stdbuf -oL` で行バッファにすると、printf も 1 行ごとの write になりました【観測】。
- **混ぜて使うときの注意**: ft_printf はすぐに write し、printf はためるので、交互に呼ぶと、出力の順番が呼んだ順と変わることがあります。この例でも、printf の 3 行は最後にまとめて出ています。p04 以降で両方を使うときは、どちらか一方にするか、`fflush(stdout)` を挟みます。

## 7. 実物を読む（musl の vfprintf）

この環境で動く glibc の printf は、書式の処理が多くのファイルに分かれていて大きいので、**musl libc 1.2.5 の `src/stdio/vfprintf.c`**（703 行、MIT ライセンス）を読みます。取得の方法は `../p01-libft/docs/memory_basics.md` の 11 節と同じ（`labs/oss/musl-1.2.5/`）。以下は、読んだ結果のまとめです（実行して確かめたものではなく、コードを読んだ結果）。

### 7.1 全体の流れは ft_printf と同じ形

`printf_core` 関数（430 行目〜）の `for (;;)` のループが、ft_printf の `while (*pos != '\0')` にあたります。

| 処理 | musl | ft_printf |
|---|---|---|
| `%` までの文字をまとめて出す | `for (a=s; *s && *s!='%'; s++);` → `out(f, a, l)` | `run_end` まで進めて `out_bytes` |
| フラグを読む | `fl |= 1U<<*s-' '`（フラグごとに 1 ビット） | `spec->minus = 1` など（フラグごとに 1 つの欄） |
| 幅・精度を読む | `getint(&s)` | `read_number` |
| 値を取り出す | `pop_arg(&arg, st, ap)` | 変換ごとの `va_arg` |
| 並べて出す | `pad(' ')` → 前置き → `pad('0')` → 本体 → `pad(' ')` | `put_padded` の [空白][前置き][0 埋め][本体][空白] |

並べ方の 4 つの部分は、ft_printf の `put_padded` と同じ順でした。

### 7.2 長さ修飾子を表（状態機械）で読む

musl は `%ld`・`%lld`・`%hhx` のような長さ修飾子（`l`・`ll`・`h`・`hh`・`z` など）に対応するため、**2 次元の表** `states[状態][文字]` を使います（49 行目〜）。

```c
static const unsigned char states[]['z'-'A'+1] = {
	{ /* 0: bare types */
		S('d') = INT, S('i') = INT, S('u') = UINT, S('x') = UINT, ...
		S('l') = LPRE, S('h') = HPRE, ...      // 'l' を読んだら「l の後」の状態へ
	}, { /* 1: l-prefixed */ ...
```

`%ld` なら、状態 0 で `l` → 状態 LPRE、そこで `d` → LONG（long を取り出す）。ft_printf は長さ修飾子を扱わないので表が要りませんでしたが、組み合わせが増えると、if を並べるより表のほうが読みやすく、漏れも見つけやすくなります。

### 7.3 格上げを、取り出す側で戻す

`pop_arg`（109 行目〜）の `char` と `short` の行:

```c
	break; case SHORT:	arg->i = (short)va_arg(*ap, int);
	break; case CHAR:	arg->i = (signed char)va_arg(*ap, int);
```

3 節の「既定の実引数の格上げ」のとおり、`char` や `short` も `int` として取り出し、それから元の型に戻しています。ft_printf の `conv_char` と同じ考え方です。

### 7.4 大文字の 16 進を、1 ビットで小文字にする

```c
static const char xdigits[16] = { "0123456789ABCDEF" };
static char *fmt_x(uintmax_t x, char *s, int lower)
{
	for (; x; x>>=4) *--s = xdigits[(x&15)]|lower;
	return s;
}
```

`lower` には `t&32`（変換の文字 `'x'` なら 32、`'X'` なら 0）が渡ります。`'A'`（0x41）に 32（ビット 5）を OR すると `'a'`（0x61）になります（`../p01-libft/src/ctype.c` の ft_toupper の図と同じビット）。数字の `'0'`〜`'9'`（0x30〜0x39）はもともとビット 5 が 1 なので、OR しても変わりません。表を 2 つ持たずに、1 つの表とビット演算で済ませています。

### 7.5 glibc と musl で結果が違う所

`case 'p':` の行は `p = MAX(p, 2*sizeof(void*));` で、ポインタを 16 桁になるまで 0 で埋めると読めます（`0x0000ffffc166a9f0` のような形）【コードを読んだ推測。musl では動かしていない】。glibc は 0 で埋めません（`0xffffc166a9f0`）【観測（テストの比較で確認）】。また glibc は NULL を `(nil)` と書きますが、musl のこの版の `%p` には `(nil)` の処理が見当たりません。printf の書式の細部は、規格が決めていない所（`%p` の形など）で、ライブラリごとに違います【仕様（`%p` の形は処理系定義）】。テストを glibc の出力と比べているのは、この環境で使われるのが glibc だからです。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| 可変長引数 | variadic arguments | 数と型が呼ぶたびに違ってよい引数（`...`） |
| レジスタ | register | CPU の中の小さな箱。AArch64 の汎用レジスタは x0〜x30、1 本 8 バイト |
| 呼び出し規約 | calling convention | 引数と戻り値をどのレジスタ・スタックに置くかの決まり（AArch64 は AAPCS64） |
| 格上げ | promotion | 小さい型の値を int や double に直すこと |
