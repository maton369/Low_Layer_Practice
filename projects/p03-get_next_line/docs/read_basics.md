# read と持ち越しの入門（p03-get_next_line を読む前に）

`get_next_line` は「1 行」を返しますが、OS が返してくれるのは「頼んだ数までのバイト」だけです。この資料は、その差を埋めるために何を覚えておく必要があり、それをどこに置くかを、実際に動かした結果で説明します。

実行例のプログラムは [`examples/reads.c`](../examples/reads.c) です。

```sh
docker compose run --rm lab bash -c 'cd projects/p03-get_next_line && make -s examples && ./build/reads'
```

## 読む順番

```
  0 docs/read_basics.md（この資料）
  1 src/gnl_int.h          fd ごとの持ち越しの型（t_fdbuf）   使う: なし
  2 src/fd_state.c         持ち越しを探す・作る・消す・広げる  使う: p01-libft
  3 src/get_next_line.c    全体の流れ                         使う: fd_state.c、p01-libft
```

## 1. read は「行」ではなく「頼んだ数までのバイト」を返す

`read(fd, buf, n)` は、fd の先から最大 n バイトを buf に入れ、実際に入れたバイト数を返します。改行は特別扱いしません。

ファイル `"hello\nworld\n"`（12 バイト）を 5 バイトずつ頼んだ結果:

```
  read(fd, buf, 5) = 5  中身 "hello"
  read(fd, buf, 5) = 5  中身 "\nworl"      ← 1 行目の改行と 2 行目の途中が一緒に来る
  read(fd, buf, 5) = 2  中身 "d\n"         ← 残りが 2 バイトしかないので 2
  read(fd, buf, 5) = 0                     ← 0 は「もう読むものがない」（EOF）
```

2 回目で、1 行目の終わり（`\n`）と 2 行目の始め（`worl`）が一緒に来ています。1 行目を返した後、`worl` を捨てずに次の呼び出しまで覚えておく必要があります。これが **持ち越し** です。

## 2. pipe では「今書かれている分」だけ返る

pipe（02-1）は、書き手が書いた分を読み手に渡す通り道です。`read` は、書かれている分が頼んだ数より少なくても、あるだけ返します。

```
  "par" と "tial\nrest" を書いてから 42 バイトを頼む
  read(fd, buf, 42) = 12  中身 "partial\nrest"   ← 2 回に分けて書かれた分が、まとめて 12 バイト
  さらに "!" を書いて 42 バイトを頼む
  read(fd, buf, 42) = 1   中身 "!"
  書き手を閉じてから頼む
  read(fd, buf, 42) = 0                         ← 書き手が全部閉じると EOF
```

そのため、「read が n より少なく返した = ファイルの終わり」とは決められません。終わりは、`read` が 0 を返したときだけです（SUBJECT.md の問い 1）。

## 3. 持ち越しを置く場所: static 変数

`get_next_line` は、呼ばれるたびに 1 行を返して終わります。関数の中のふつうの変数（スタックに置かれる）は、関数が終わると消えるので、持ち越しを次の呼び出しまで覚えておけません。

関数の中で `static` を付けた変数は、プログラムのデータ領域に置かれ、プログラムの最初から最後まで残ります。実行した結果の番地:

```
  関数の中の static 変数 calls      0xaaaabe760014   2 回呼んでも同じ番地。値は 2（前の呼び出しの続き）
  関数の外の static 変数            0xaaaabe760018   ← 同じ領域
  関数の中のふつうの変数（スタック）0xffffd1e70db4   ← 離れた場所。関数が終わると消える
  malloc した箱（ヒープ）           0xaaaabfbb0020
```

`get_next_line` では、`static t_fdbuf *states` に持ち越しの状態（fd ごとに 1 つ、連結リスト）の番地を置きます。持ち越しのバイトそのものは malloc した箱に入れ、EOF かエラーで free します（`src/fd_state.c` の `state_remove`）。

**寿命の注意（SUBJECT.md の問い 2）**: EOF まで読めば状態は消えますが、途中で読むのをやめると、状態は static 変数からたどれるまま残ります。プログラムの終わりまで残り、終わるときに OS がまとめて回収します。LeakSanitizer は、static 変数からたどれる箱を既定ではリークに数えません（5 節で確かめた【観測】）。しかし、たくさんの fd を途中まで読んで閉じることを繰り返すと、箱が増え続けます。

## 4. 持ち越しの箱は 2 倍ずつ伸ばす

BUFFER_SIZE = 1 で 10 万バイトの行を読むと、`read` を 10 万回呼び、そのたびに 1 バイトずつ持ち越しが長くなります。

| 伸ばし方 | 写すバイト数の合計（行の長さ L） |
|---|---|
| 読むたびに新しい箱を作って全部写す（`strjoin` で連結） | 1 + 2 + … + L ≒ L² / 2（10 万なら約 50 億） |
| 足りなくなったら 2 倍の箱にして写す | 64 + 128 + … + L ≒ 2L（10 万なら約 20 万） |

後者は 01-1 の動的配列と同じ考え方です（`src/fd_state.c` の `state_reserve`）。

## 5. 観測の実演（strace と LeakSanitizer）

BUFFER_SIZE = 4 でビルドした get_next_line で、`"ab\ncde"` のファイルを読むプログラム（[`examples/gnl_trace.c`](../examples/gnl_trace.c)）を動かしました。

```sh
docker compose run --rm lab bash projects/p03-get_next_line/examples/run_observe.sh
```

### 5.1 read の呼ばれ方（strace）

```
read(3, "ab\nc", 4)                     = 4      ← 1 回目の呼び出し。改行の後ろの "c" も一緒に来る
read(3, "de", 4)                        = 2      ← 2 回目の呼び出し。残りが 2 バイトしかない
read(3, "", 4)                          = 0      ← 2 回目の呼び出しの続き。EOF → "cde" を返す
read(3, "", 4)                          = 0      ← 3 回目の呼び出し。新しい状態で EOF → NULL
```

`src/get_next_line.c` の冒頭のコメントに書いた順と同じでした【観測】。この 4 回より前にも fd 3 の read が表示されますが、それは ASan が起動時に自分の情報（`/proc/self/maps` など）を読んだものです。また、strace で動かしている間は LeakSanitizer が動きません（`LeakSanitizer does not work under ptrace` と表示された。strace も gdb も ptrace という同じ仕組みを使うため【環境】）。

### 5.2 途中で読むのをやめると、何が残るか（LeakSanitizer）

1 行だけ読んでやめる（持ち越しの `"c"` が残る）と:

```
（既定の設定）            何も報告しない。終了コード 0
（use_globals=0 の設定）  Direct leak of 48 byte(s) ... in state_get src/fd_state.c:29
                          Indirect leak of 64 byte(s) ... in state_reserve src/fd_state.c:106
```

- 既定では、LeakSanitizer は static 変数（グローバルの領域）からたどれる箱をリークに数えません【観測】。`states` から状態の箱がたどれるので、報告されません。
- `LSAN_OPTIONS=use_globals=0`（グローバルの領域を「たどる起点」にしない設定）にすると、残った 2 つの箱が見えました。48 バイトは状態の箱（`t_fdbuf`。`gnl_int.h` に書いた大きさ）、64 バイトは持ち越しの箱です【観測】。同時に報告された 4096 バイトは、テストのプログラムが使った stdio（printf）の出力のバッファです。
- 「Direct」は起点からもたどれない箱、「Indirect」は Direct の箱からだけたどれる箱です（持ち越しの箱は、状態の箱の `data` からたどれる）。

## 6. 実物を読む（glibc の getline）

この環境の glibc 2.43 の `libio/iogetdelim.c`（136 行。`getline` はこの `getdelim` に改行を渡したもの）を読みました。取得の方法は `scripts/fetch_oss.sh`（git 管理外の `labs/oss/glibc-2.43/`）。glibc のライセンスは LGPL です。以下は、読んだ結果のまとめです。

### 6.1 持ち越しは FILE の中にある

```c
  len = fp->_IO_read_end - fp->_IO_read_ptr;      // FILE のバッファに、まだ読んでいないバイトが len ある
  ...
      t = (char *) memchr ((void *) fp->_IO_read_ptr, delimiter, len);   // その中に改行があるか
      ...
      memcpy (*lineptr + cur_len, (void *) fp->_IO_read_ptr, len);
      fp->_IO_read_ptr += len;                    // 返した分だけ読む位置を進める
      ...
      if (t != NULL || __underflow (fp) == EOF)   // 改行があれば終わり。なければ FILE に読み足す
	break;
```

| 役割 | glibc | get_next_line |
|---|---|---|
| 読みすぎた分（持ち越し） | `FILE` のバッファ（`_IO_read_ptr` 〜 `_IO_read_end`） | `t_fdbuf` の `data[start]` 〜 `data[len − 1]` |
| 改行を探す | `memchr` | `ft_memchr` |
| 読み足す | `__underflow(fp)`（中で read） | `read(fd, …, BUFFER_SIZE)` |
| 状態の置き場所 | 呼び出し側が持つ `FILE *`（fopen で作る） | 関数の中の `static` の連結リスト |
| 行の箱 | 呼び出し側の `*lineptr`（使い回す） | 毎回 malloc して返す |

いちばん大きな違いは、**状態を誰が持つか** です。glibc では、持ち越しは `FILE` という、呼び出し側が持つ構造体の中にあります。fclose で消えるので、途中で読むのをやめても、fclose すれば残りません。get_next_line は fd（ただの整数）しか受け取らないので、関数の中の static に持つしかなく、そのため 5.2 のように残ります。

### 6.2 行の箱は 2 倍に伸ばし、使い回す

```c
  if (*lineptr == NULL || *n == 0)
    {
      *n = 120;                                    // 最初は 120 バイト
      *lineptr = (char *) malloc (*n);
  ...
      needed = cur_len + len + 1;
      if (needed > *n)
	{
	  if (needed < 2 * *n)
	    needed = 2 * *n;  /* Be generous. */      // 足りなければ、少なくとも 2 倍
	  new_lineptr = (char *) realloc (*lineptr, needed);
```

- 行を入れる箱は、呼び出し側から受け取り（`*lineptr` と大きさ `*n`）、足りなければ 2 倍に伸ばして返します。次の呼び出しでも同じ箱を使い回すので、行ごとの malloc と free が要りません。
- 伸ばし方は、4 節の「2 倍ずつ」と同じです（`state_reserve` も同じ）。
- 戻り値は読んだバイト数です。行の中に `\0` が入っていても、長さで分かります（get_next_line は文字列で返すので、行の中の `\0` の後ろは呼び出し側から見えない）。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| EOF | end of file | もう読むものがない状態。`read` が 0 を返す |
| 持ち越し | leftover / remainder | 読んだけれど、まだ行として返していないバイト |
| static 変数 | static storage duration | プログラムの最初から最後まで残る変数。関数の中に書いても、呼び出しをまたいで値が残る |
| ptrace | ptrace | 別のプロセスを止めて中を見るためのシステムコール。strace と gdb が使う |
| LeakSanitizer | LeakSanitizer | プログラムの終わりに、どこからもたどれない箱を報告する道具（ASan の一部） |
| データ領域 | data / bss segment | static 変数が置かれるメモリの領域（00-5 の ELF の .data・.bss） |
