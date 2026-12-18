# ビルドとリンクの入門（p45-build_link）

`make` で `libft.a` を作り、後の課題でそれを使うとき、裏で何が起きているかを実演します。題材は p01-libft と、`ft_strlen` だけを使う小さなプログラム [`demo/main.c`](../demo/main.c) です。

```sh
docker compose run --rm lab bash projects/p45-build_link/demo/run_demo.sh
```

以下の出力は、この環境（aarch64 の Linux、GCC、GNU ld、glibc 2.43）で実際に出たものです【観測】。00-5（ELF と ABI）の内容を、自分のライブラリで見直す位置づけです。

## 読む順番

```
  0 docs/build_link.md（この資料）
  1 demo/main.c        ft_strlen だけを使うプログラム
  2 demo/dup.c         ft_strlen をもう 1 つ定義する（エラーの再現用）
  3 demo/run_demo.sh   1〜6 節の手順
  4 ../p01-libft/Makefile   6 節で直した Makefile
```

## 1. ソースから実行ファイルまでの 4 段階

`cc main.c` は、実際には 4 つの段階を続けて行っています。途中で止めると、それぞれの結果が見えます。

| 段階 | 命令 | 結果 | 中身 |
|---|---|---|---|
| 前処理 | `cc -E` | `main.i`（3145 バイト） | `#include` を展開し、マクロを置き換えた C のソース |
| コンパイル | `cc -S` | `main.s`（504 バイト） | アセンブリ（CPU の命令を文字で書いたもの） |
| アセンブル | `cc -c` | `main.o`（1432 バイト） | オブジェクトファイル（`ELF 64-bit LSB relocatable`。機械語だが、まだ番地が決まっていない） |
| リンク | `cc main.o …` | 実行ファイル | 複数のオブジェクトファイルとライブラリをつなぎ、番地を決めたもの |

`main.s` の最初の部分:

```
main:
	cmp	w0, 1        ← argc（w0 レジスタ）と 1 を比べる
	bgt	.L8          ← 1 より大きければ .L8 へ（そこで ft_strlen を呼ぶ）
	mov	w0, 0        ← そうでなければ 0 を
	ret              ← 戻り値として返す
```

`-O1` の最適化で、`argc > 1` の判定が先に来ています【観測】。

## 2. オブジェクトファイルのシンボル（nm）

オブジェクトファイルには、**自分が定義している名前** と、**ほかで定義されているはずの名前** の一覧（シンボル表）が入っています。`nm` で見ました。

```
--- main.o
                 U ft_strlen        ← U（undefined）: 使うが、ここにはない
0000000000000000 T main             ← T（text）: ここで定義している関数。番地は .o の中での位置
--- str.o（一部）
                 U ft_memcpy        ← ft_strdup が mem.o の ft_memcpy を使う
0000000000000000 T ft_strlen
000000000000002a8 T ft_strdup
```

リンクとは、すべての `U` を、どこかの `T` に結び付ける作業です。結び付け先が見つからないと「undefined reference」、2 つ見つかると「multiple definition」になります（4 節）。

## 3. 静的ライブラリは「.o を束ねたもの」

`ar rcs libft.a ctype.o mem.o str.o …` で作る `libft.a` は、オブジェクトファイルをそのまま束ねたものです（`ar t libft.a` で中身の一覧が見られる）。

`main.o` と `libft.a` をリンクした実行ファイルに入った `ft_` の関数:

```
ft_bzero ft_memchr ft_memcmp ft_memcpy ft_memmove ft_memset          ← mem.o の全部
ft_strchr ft_strdup ft_strlcat ft_strlcpy ft_strlen ft_strncmp ft_strnstr ft_strrchr   ← str.o の全部
```

- `main` が使うのは `ft_strlen` だけですが、リンカは **`ft_strlen` を含む `str.o` を丸ごと** 取り込みました。
- `str.o` の中の `ft_strdup` が `ft_memcpy`（`U`）を使うので、それを含む `mem.o` も丸ごと取り込みました。
- `ctype.o`・`conv.o` などは取り込まれていません【観測】。

静的ライブラリから取り込む単位は、関数ではなく **オブジェクトファイル（.o）** です【環境（GNU ld の静的ライブラリの扱い）】。p01 で関数をファイルに分けたことが、実行ファイルの大きさに効きます。

## 4. リンクのエラーを再現する

| 書き方 | エラー | 理由 |
|---|---|---|
| `cc main.o -o x`（ライブラリを渡し忘れ） | `undefined reference to 'ft_strlen'` | `U ft_strlen` の結び付け先がない |
| `cc -L. -lft main.o -o x`（ライブラリを先に書く） | 同じ `undefined reference` | 下の説明 |
| `cc main.o dup.o str.o mem.o -o x` | `multiple definition of 'ft_strlen'; … first defined here` | `T ft_strlen` が dup.o と str.o の 2 つにある |

2 つ目が分かりにくい点です。GNU ld は、コマンドラインを **左から順に 1 回だけ** 見ます。静的ライブラリに来たとき、「その時点で足りていない名前（`U`）」を含む .o だけを取り込みます。`-lft` を先に書くと、その時点ではまだ `main.o` を読んでいないので、足りない名前がなく、何も取り込みません。後から `main.o` の `U ft_strlen` が出てきても、もうライブラリには戻りません【環境（GNU ld の動作）】。そのため、**ライブラリは、それを使う .o より後ろに書きます**。

エラーの文の読み方: `main.c:(.text+0x1c)` は「main.c から作った .o の、コードの領域の 0x1c バイト目で使っている」、`collect2: error: ld returned 1 exit status` は「リンカ（ld）が失敗した」という意味です。

## 5. 共有ライブラリ（動的リンク）

`-fPIC`（どの番地に置かれても動くコード）でコンパイルし、`-shared` で `libft.so.1.0` を作りました。

### 5.1 実行ファイルに入るのは「名前」だけ

```
--- main_dynamic の NEEDED（実行時に要るライブラリ）
 (NEEDED)   Shared library: [libft.so.1]
 (NEEDED)   Shared library: [libc.so.6]
--- libft.so.1.0 の SONAME
 (SONAME)   Library soname: [libft.so.1]
```

動的リンクの実行ファイルには、`ft_strlen` のコードは入らず、「実行するときに `libft.so.1` が要る」という名前だけが入ります。名前は、リンクしたライブラリの SONAME（`-Wl,-soname,libft.so.1` で付けた）から来ます。ファイル名 `libft.so.1.0` → `libft.so.1` → `libft.so` のリンクは、版の付け方の慣例です（互換が壊れる変更で SONAME の数字を上げる）。

大きさ: `main_static` 71064 バイト、`main_dynamic` 70416 バイトで、ほとんど同じでした【観測】。どちらも libc は動的にリンクしていて、静的に入ったのは libft の 2 つの .o（数百バイト）だけだからです。大きさの大部分は、領域の並べ方（ページの大きさへの揃え）によると考えられます【推測】。

### 5.2 実行するときにライブラリを探すのはローダ

```
--- そのまま動かす
./main_dynamic: error while loading shared libraries: libft.so.1: cannot open shared object file
終了コード 127
--- LD_LIBRARY_PATH=. を付けて動かす
終了コード 5
```

実行ファイルを起動すると、まず **動的ローダ**（`/lib/ld-linux-aarch64.so.1`）が動き、NEEDED のライブラリを探して読み込みます。`libft.so.1` は標準の場所にないので見つからず、プログラムは 1 行も動かずに終わりました。`LD_LIBRARY_PATH=.`（ここも探して、という環境変数）を付けると動きます。

`LD_DEBUG=libs` で、ローダが探す様子が見えます。

```
find library=libft.so.1 [0]; searching
  trying file=./libft.so.1                                   ← LD_LIBRARY_PATH の . で見つかる
find library=libc.so.6 [0]; searching
  trying file=./libc.so.6                                    ← libc も先に . を探す（ない）
  trying file=/usr/lib/aarch64-linux-gnu/libc.so.6           ← 標準の場所で見つかる
```

### 5.3 実行ファイルに探す場所を埋め込む（RUNPATH）

`-Wl,-rpath,'$ORIGIN'` でリンクすると、「実行ファイルのある場所も探して」という情報が実行ファイルに入ります。

```
 (RUNPATH)   Library runpath: [$ORIGIN]
LD_LIBRARY_PATH なしで終了コード 5
 search path=/work/projects/p45-build_link/build   (RUNPATH from file ./main_runpath)
```

`$ORIGIN` は、ローダが実行ファイルのディレクトリに置き換えます。アプリと一緒にライブラリを配るときに使う方法です。

### 5.4 呼び出しは PLT を通る

```
 7c4:	bl	640 <ft_strlen@plt>
```

`main_dynamic` の中では、`ft_strlen` を直接呼ばずに、`ft_strlen@plt`（PLT: 手続きの結び付けの表）という小さな中継を呼んでいます。`ft_strlen` の本当の番地は、ライブラリを読み込むまで決まらないので、中継の表に後から書き込みます。`LD_DEBUG=bindings` が、その結び付けを表示しました。

```
binding file ./main_dynamic [0] to ./libft.so.1 [0]: normal symbol `ft_strlen'
```

## 6. Make は、変わったファイルだけを作り直す

この課題の実演で、**p01 の Makefile が、変わったファイルだけを作り直していない** ことが分かりました。`mem.c` を 1 つ変えただけで、7 つの .c を全部コンパイルし直していました。全部のソースを 1 つの規則（`$(foreach …)`）でコンパイルしていたためです。

`.c` ごとに `.o` を作る規則と、ヘッダの依存の自動生成（`-MMD -MP`）に直しました（`../p01-libft/Makefile`）。

```make
OBJS    := $(patsubst src/%.c,build/%.o,$(SRCS))

$(NAME): $(OBJS)                 # libft.a は .o に依存する
	ar rcs $@ $^

build/%.o: src/%.c               # .o は同じ名前の .c に依存する（パターンの規則）
	@mkdir -p build
	$(CC) $(CFLAGS) $(INC) -MMD -MP -c $< -o $@

-include $(OBJS:.o=.d)           # -MMD が書いた「.o がどのヘッダを読んだか」を依存に加える
```

直した後の動き:

```
--- 1 回目                     src/conv.c src/ctype.c src/gen.c src/list.c src/mem.c src/put.c src/str.c
--- mem.c だけを変えた後        src/mem.c ar rcs                      ← mem.c だけ作り直し、束ね直す
--- 何も変えずにもう一度        make: Nothing to be done for 'all'.
--- ヘッダ libft.h を変えた後   src/conv.c … src/str.c                ← 全部（全部の .c が libft.h を読む）
--- build/mem.d                 build/mem.o: src/mem.c include/libft.h
```

Make は、規則の左（作るもの）と右（材料）のファイルの更新時刻を比べ、材料のほうが新しいときだけ作り直します。`-MMD` がないと、ヘッダを変えても .o が作り直されず、古い定義のまま動く、という見つけにくい不具合になります。

## 7. 実物を読む（glibc のローダがライブラリを探す順番）

5.2 で動いたローダが、どの順番でライブラリを探すかを、glibc 2.43 の `elf/dl-load.c`（2305 行）の `_dl_map_new_object` 関数で読みました（1970〜2110 行目付近。取得は `scripts/fetch_oss.sh`、`labs/oss/glibc-2.43/`）。以下は読んだ結果のまとめです。

```c
      /* When the object has the RUNPATH information we don't use any RPATHs.  */
      if (loader == NULL || loader->l_info[DT_RUNPATH] == NULL)
	{ /* First try the DT_RPATH of the dependent object ... */ }
      /* Try the LD_LIBRARY_PATH environment variable.  */
      /* Look at the RUNPATH information for this binary.  */
	  /* Check the list of libraries in the file /etc/ld.so.cache, ... */
      /* Finally, try the default path.  */
```

| 順 | 探す場所 | 5 節での例 |
|---|---|---|
| 1 | RPATH（古い埋め込みの形）。ただし RUNPATH を持つ実行ファイルでは使わない | — |
| 2 | `LD_LIBRARY_PATH` | 5.2 の `./libft.so.1` |
| 3 | RUNPATH | 5.3 の `$ORIGIN` |
| 4 | `/etc/ld.so.cache`（`ldconfig` が作る一覧） | — |
| 5 | 既定の場所（`/usr/lib/aarch64-linux-gnu` など） | 5.2 の libc |

5.2 の `LD_DEBUG` の出力で、libc を探すときに先に `./libc.so.6` を試したのは、2 番の `LD_LIBRARY_PATH` が先に来るからです。RPATH が `LD_LIBRARY_PATH` より先に来て上書きできないことが問題になったため、後から RUNPATH（`LD_LIBRARY_PATH` の後）が加わった、という経緯が知られています【推測。glibc の履歴は確かめていない】。今の GNU ld は、`-rpath` で RUNPATH を書きました（5.3 の出力）【観測】。

`LD_DEBUG` の `find library=… searching` という文は、この関数の `_dl_debug_printf ("find library=%s [%lu]; searching\n", …)` が出しています。道具の出力の文から、それを出したコードを探すのは、知らないソフトウェアを読むときの入口の見つけ方の 1 つです。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| オブジェクトファイル | object file | 1 つの .c から作った機械語。番地はまだ決まっていない（`.o`） |
| シンボル | symbol | 関数や変数の名前と、その位置。`T` は定義、`U` は未定義（ほかにあるはず） |
| リンカ | linker | オブジェクトファイルとライブラリをつなぎ、番地を決める（GNU ld） |
| 静的ライブラリ | static library | .o を束ねたもの（`.a`）。リンクのときに実行ファイルにコピーされる |
| 共有ライブラリ | shared library | 実行するときに読み込むライブラリ（`.so`）。複数のプログラムで共有される |
| 動的ローダ | dynamic loader | 起動時に共有ライブラリを探して読み込み、名前を結び付けるプログラム（ld.so） |
| SONAME | — | 共有ライブラリが名乗る名前。実行ファイルの NEEDED に入る |
| PLT | procedure linkage table | 共有ライブラリの関数を呼ぶための中継の表 |
