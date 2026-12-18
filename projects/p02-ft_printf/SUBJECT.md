# p02-ft_printf: printf の書式解析と数値変換を自作する

42 の ft_printf を参考に独自に設計した課題（`docs/42_MAPPING.md`）。

## 目的

可変長引数（`stdarg.h`）がどう渡され、どう取り出されるか、書式文字列を状態機械として解析する方法、整数を任意の基数の文字列にする方法を、自分で書いて説明できるようにする。

## 前提と依存

- 前提: 00-1（2 の補数、基数変換）、00-3（呼び出し規約。可変長引数はレジスタとスタックで渡る）
- 依存: p01-libft（使ってよい。テストは libft のソースも一緒にビルドする）

## 仕様

- `int ft_printf(const char *fmt, ...)`（`include/ft_printf.h`）
- 出力は `write(1, ...)` で直接書く。戻り値は書いたバイト数（glibc の `printf` と同じ）。write が失敗したら -1
- 変換（必須、テストのグループ core）: `%c` `%s` `%p` `%d` `%i` `%u` `%x` `%X` `%%`。結果は glibc の `printf` と同じ（`%s` に NULL は `(null)`、`%p` に NULL は `(nil)`）
- フラグ（発展、グループ flags）: 幅、`-`、`0`、`.精度`、`#`、`+`、空白。組み合わせの規則も glibc と同じ
- `make` で `libftprintf.a` を作る

### 使える関数

`write`、`malloc`、`free`、`va_start`・`va_arg`・`va_copy`・`va_end`、p01-libft の関数。printf の仲間（`snprintf` など）は使わない。

## 完了条件

- `make test` の core が通る（flags は発展）
- 下の問いに答えられる

## 説明できるか

1. `va_arg(ap, int)` で `char` を取り出してはいけないのはなぜか（既定の実引数の格上げ）
2. 00-3 で見た AArch64 の呼び出し規約で、`ft_printf("%d %d", 1, 2)` の 3 つの引数はどこに置かれるか。可変長引数の関数の中で `va_list` はそれをどう辿るか（推測でよいので、`va_list` の型の定義と照らす）
3. `%u` に -1 を渡すと何が表示されるか。それはなぜか
4. 書いたバイト数を戻り値にするには、1 回の書き込みごとに何を確かめる必要があるか（write の部分書き込み）
5. 1 文字ずつ `write` する実装と、バッファにためてまとめて書く実装の違いは何か。strace で write の回数を比べるとどうなるか

## 発展

- 1 文字ずつ write する版とバッファ版で、1 万行の出力の時間と write の回数（`strace -c`）を比べる
- glibc の `vfprintf` の書式解析（`stdio-common/vfprintf-internal.c`）の構造を読み、状態の持ち方を比べる

## 参考

- man: `printf(3)`（変換とフラグの定義）、`stdarg(3)`
- C17 規格 7.16（可変長引数）、7.21.6.1（fprintf の書式）
