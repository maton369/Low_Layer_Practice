# p01-libft: C 標準ライブラリの一部を自作する

42 の Libft を参考に独自に設計した課題（`docs/42_MAPPING.md`）。

## 目的

文字列とメモリを扱う関数が、ポインタ・終端の NUL・符号なしの大きさ・確保と解放をどう扱っているかを、自分で書いて説明できるようにする。ここで作る `libft.a` は、後の C の課題（p02〜p09）でリンクして使う。

## 前提と依存

- 前提: 00（整数の表現、メモリ配置）、01-1（動的配列と所有権の規約）、01-2（連結リスト）
- 依存する課題: なし

## 仕様

- 関数の一覧と契約は `include/libft.h`（変更しない）。libc に同じ名前の関数があるものは、その関数と同じ結果を返す（`"C"` ロケール）
- 文字列を新しく作る関数は `malloc` した領域を返す。確保に失敗したら、それまでに確保したものを解放して `NULL` を返す（リークしない）
- `ft_calloc` は `nmemb * size` があふれるなら `malloc` を呼ばずに `NULL` を返す
- `make` で `libft.a` を作る。ファイルの分け方は自由（`src/` の下の `.c` をすべてビルドする）

### 使える関数

`malloc`、`free`、`write` だけ。`<string.h>`・`<ctype.h>`・`<stdlib.h>` の他の関数は使わない（自作する対象なので）。

## 完了条件

- `make test` がすべて通る（ASan・UBSan・LeakSanitizer でエラーなし）
- 下の「説明できるか」に、コードを見ながら自分の言葉で答えられる

## テスト

`tests/test_libft.c`。グループごとに実行できる: `./build/test_libft mem str`。

| グループ | 確かめること |
|---|---|
| ctype | -1（EOF）と 0〜255 のすべての値で `<ctype.h>` と一致 |
| mem | 乱数の 1000 回で libc と一致。memmove の重なり（両方向）、n の外を変えない、`n == 0` で NULL を読まない |
| str | 複数の文字列で libc と一致。strlcpy・strlcat の size の境界、strchr の NUL、strnstr の len の境界と途中で一致に失敗した後の再開 |
| conv | atoi の空白・符号・数字以外、itoa の INT_MIN、calloc のあふれ |
| gen | substr の範囲外、strtrim の全部消える場合、split の連続した区切り・空文字列 |
| put | pipe に書いて読み戻す。putnbr の INT_MIN |
| list | 追加・走査・解放の回数、lstmap の途中の失敗で作りかけを解放する |

## 説明できるか（口頭試問の代わり）

1. `ft_memcpy` と `ft_memmove` の違いは何か。memmove はどの場合に後ろからコピーするか。なぜ memcpy は重なりを未定義にしているのか（性能の観点で）
2. `ft_strlcpy` が `strlen(src)` を返すのはなぜか。呼び出し側はその値で何を判定できるか
3. `ft_memchr` で `c` を `unsigned char` に変換するのはなぜか。`char` が符号付きの環境で 0x80 以上の値を比べると何が起きるか
4. `ft_itoa(INT_MIN)` を「符号を外してから桁を出す」方法で書くと何が起きるか（00-1）
5. `ft_calloc(SIZE_MAX / 2, 4)` が NULL を返すべき理由と、検査しないと何が起きるか（01-1）
6. `ft_split` の途中で malloc が失敗したとき、何を解放する必要があるか。テストでどう確かめられるか

## 発展（テストが通った後）

- `ft_strlen` と glibc の `strlen` の速さを、長さ 10・1000・100 万の文字列で比べる。glibc の実装（ワード単位・SIMD）を読み、差の理由を説明する（00-4）
- `ft_memcpy` を 1 バイトずつと 8 バイトずつで比べる。アラインメントがずれた場合はどうなるか

## 参考

- man: `memcpy(3)`、`memmove(3)`、`strlcpy(3)`（libbsd・glibc 2.38 以降）、`strnstr(3)`（libbsd）、`atoi(3)`
- C17 規格 7.24（文字列の扱い）
