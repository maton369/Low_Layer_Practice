# mmap の入門（p22-xv6_mmap、02-7）

**公開の条件**: この課題は MIT 6.1810 の mmap lab を使います。講義の規則で解答を公開できないので、解答（VMA、ページフォルトでの読み込み、munmap と書き戻し、fork・exit・exec の扱い）は `labs/xv6-labs-2025/`（git 管理外）にだけ置きました。この資料に書くのは、xv6 の本・公開されている xv6 のコード・課題文で分かる原理と、Linux 側の観測だけです。

結果（2026-12-18）: `make grade` 170/170（mmaptest の 11 項目、usertests、time）。

## 読む順番

```
  0 docs/mmap_basics.md（この資料）
  1 p18（ページテーブル）・p20（ページフォルトで写す）・p21（inode と readi・writei）の資料
  2 labs/xv6-labs-2025/ の kernel/vm.c の vmfault → kernel/fs.c の readi・writei → kernel/file.c の filewrite・filedup
  3 解答（labs/ の中だけ）: kernel/sysfile.c の最後（mmap lab）、kernel/proc.h の struct vma、records/mmaptest.out
  4 examples/mmapfile.c → examples/run_observe.sh（Linux での観測）
```

## 1. mmap は何をするか

`mmap` は、ファイルの中身を **プロセスの番地の範囲に見せます**。`read` で自分の箱に写す代わりに、ポインタでファイルを読み書きできます。

```
  read の場合                               mmap の場合
  ファイル ──read──> buf（自分の箱に写す）    ファイル ═══> 番地 0x3fffffc000〜（触ると、その場でページが読み込まれる）
  buf[0] を読む                              p[0] を読む
```

課題の約束（課題文）:

- `mmap` 自体は、物理メモリを確保せず、ファイルも読みません。**触ったときのページフォルトで** 4096 バイトずつ読み込みます（p20 のコピーオンライトと同じく、フォルトで仕事をする）。大きなファイルでもすぐに `mmap` でき、物理メモリより大きなファイルも写せます。
- `MAP_SHARED`: 書いた内容をファイルに戻す。`MAP_PRIVATE`: 戻さない。
- `munmap` は、範囲の前の端・後ろの端・全体だけを外します（真ん中に穴は開けない）。`MAP_SHARED` で書いたページは、外す前にファイルに書き戻します。
- `exit` は、全部を `munmap` したのと同じにします。`fork` の子は、同じ範囲を持ちます。

## 2. VMA: ページテーブルの外に、範囲の記録を持つ

mmap の範囲は、触るまでページテーブルに項目がありません。そのため、ページフォルトが起きたときに「この番地は mmap の範囲か、どのファイルの何バイト目か」を知る **別の記録** が必要です。これが **VMA**（virtual memory area）です。課題文のヒントは、プロセスごとに 16 個の固定の配列で足りる、としています。

```
  VMA の 1 つ: 番地 0x3fffffc000、大きさ 8192、権限 READ|WRITE、MAP_SHARED、ファイル（struct file）、ファイルの位置 0

  ページフォルト（番地 0x3fffffd123）
    → VMA を探す: 0x3fffffc000 ≦ 0x3fffffd123 < 0x3fffffe000 なので、この VMA
    → ファイルの位置 = 0 + (0x3fffd000 − 0x3fffc000) = 4096 バイト目から 4096 バイトを readi で読む
    → 新しいページに入れて、ページテーブルに V R W U で対応させる
```

- VMA は **ファイルの参照を 1 つ持ちます**（`filedup`）。`mmap` の後に `close(fd)` しても、写した範囲は使い続けられます（mmaptest の「read/write」が確かめる）。
- 書き戻しでは、ファイルの大きさを超えた部分は書きません。1.5 ページのファイルを 2 ページで写した場合、2 ページ目の後ろ半分を書き戻すと、ファイルが伸びてしまうからです（mmaptest の「dirty」が、読める長さで確かめる）。
- 書かれたページだけを書き戻すには、ページテーブルの D ビット（p18 の権限の表）を見ます。

## 3. 観測（この環境の Linux）

```sh
docker compose run --rm lab bash projects/p22-xv6_mmap/examples/run_observe.sh
```

```
1. MAP_SHARED の 256 ページを読む: マイナーページフォルト 16 回
2. MAP_SHARED に 'S' を書いた直後、read で見たファイルの先頭: 'S'
3. MAP_PRIVATE の先頭（書く前）: 'S'（MAP_SHARED で書いた 'S' が見える）
   MAP_PRIVATE の 2 ページ目に 'P' を書く: フォルト 1 回、MAP_SHARED の同じ位置: 'A'
===== 5. 実行ファイルも mmap で写されている（このシェルの /proc/self/maps の先頭）
aaaac1390000-aaaac1c5c000 r-xp 00000000 00:41 33829372   /usr/lib/cargo/bin/coreutils/head
aaaac1c6f000-aaaac1dc0000 r--p 008cf000 00:41 33829372   /usr/lib/cargo/bin/coreutils/head
aaaac1dc0000-aaaac1dc6000 rw-p 00a20000 00:41 33829372   /usr/lib/cargo/bin/coreutils/head
```

### 3.1 256 ページを読んで、フォルトは 16 回

【観測】xv6 の解答では、触ったページごとに 1 回フォルトします。Linux では 256 ページで 16 回でした。

Linux は、ファイルの mmap の読み込みのフォルトで、周りのページ（**fault-around**）もまとめてページテーブルに対応させます。既定の量は 65536 バイト = 16 ページです【仕様（Linux 7.0 の mm/memory.c の `fault_around_pages = 65536 >> PAGE_SHIFT`）】。256 ÷ 16 = 16 回と合います。設定の値（`/sys/kernel/debug/fault_around_bytes`）は、このコンテナからは読めませんでした【環境】。

周りのページをまとめて対応させられるのは、ファイルの中身がすでに **ページキャッシュ**（カーネルが持つ、ファイルの中身の写し）にあり、ページテーブルの項目を書くだけで済むからです。xv6 の解答はページごとに `readi` でディスクから自分のページに写すので、この方法は使えません。

### 3.2 MAP_SHARED に書いた内容が、すぐ read で見える

【観測】`MAP_SHARED` に書いた直後、`munmap` も `msync` もせずに `read` でファイルを読むと、書いた 'S' が見えました。

Linux の `MAP_SHARED` の範囲は、ページキャッシュの **同じ物理ページ** をそのまま対応させます。`read` もそのページキャッシュから読むので、同じものが見えます。ディスクへの書き出しは、後でカーネルがまとめて行います。

xv6 の解答は、mmap 用に自分のページを確保してファイルから写すので、`munmap` か `exit` で書き戻すまで、`read` からは見えません。課題文も「同じファイルを `MAP_SHARED` で写したプロセスどうしが、物理ページを共有しなくてよい」としています（共有するのは、課題文が挙げる発展課題の 1 つ）。

### 3.3 MAP_PRIVATE は、書いたときに写す

【観測】`MAP_PRIVATE` の範囲は、書く前は `MAP_SHARED` で書いた 'S' が見えました（同じページキャッシュを読んでいる）。2 ページ目に書くと 1 回フォルトし、その後も `MAP_SHARED` の同じ位置は 'A' のままでした。

`MAP_PRIVATE` は、読むだけのうちはページキャッシュを共有し、**書いたときに自分だけのページに写します**（p20 のコピーオンライトそのもの。4 節のコード）。

### 3.4 実行ファイルも mmap で写されている

【観測】`/proc/self/maps` の先頭の 3 行は、実行ファイル（`head`）の範囲でした。命令の部分（`r-xp`、ファイルの位置 0）と、読むだけのデータ（`r--p`）と、書けるデータ（`rw-p`）が、それぞれファイルの別の位置から写されています。末尾の `p` は private（`MAP_PRIVATE`）です。プログラムの起動（`execve`）と共有ライブラリの読み込み（p45）は、mmap の上に作られています。

【環境】この環境の `head` は `/usr/lib/cargo/bin/coreutils/head` で、Rust で書かれた coreutils（uutils）でした。

## 4. 実物を読む（Linux のファイルの mmap のフォルト）

Linux 7.0 の `mm/memory.c`（p20 で取得済み）。ファイルを写した範囲でフォルトすると、`do_fault` が 3 つに分けます。

```c
	} else if (!(vmf->flags & FAULT_FLAG_WRITE))
		ret = do_read_fault(vmf);
	else if (!(vma->vm_flags & VM_SHARED))
		ret = do_cow_fault(vmf);
	else
		ret = do_shared_fault(vmf);
```

| 場合 | Linux | xv6 の課題 |
|---|---|---|
| 読む | `do_read_fault`: ページキャッシュのページを対応させる。周りの 16 ページも（fault-around） | 新しいページに `readi` で写す |
| `MAP_PRIVATE` に書く | `do_cow_fault`: 新しいページを取り、ページキャッシュのページから写す | 読むときと同じ（最初から自分のページ） |
| `MAP_SHARED` に書く | `do_shared_fault`: ページキャッシュのページを書けるように対応させ、書かれた印を付ける | 自分のページに書き、munmap・exit で `writei` |

`do_cow_fault` の中身:

```c
	folio = folio_prealloc(vma->vm_mm, vma, vmf->address, false);
	if (!folio)
		return VM_FAULT_OOM;

	vmf->cow_page = &folio->page;

	ret = __do_fault(vmf);
	...
	if (copy_mc_user_highpage(vmf->cow_page, vmf->page, vmf->address, vma)) {
```

- 新しいページを先に取り（`folio_prealloc`）、ファイルのページを取ってきて（`__do_fault`）、写します（`copy_mc_user_highpage`）。p20 の xv6 の解答の「新しいページを取り、写してから、古いページを手放す」と同じ順番です。
- `_mc` は machine check（メモリの故障）の意味で、写す途中で壊れたメモリを読んでも止まらずに失敗を返す版と考えられます【推測（関数の中身は読んでいない）】。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| mmap | memory map | ファイル（や無名のメモリ）を、プロセスの番地の範囲に見せる |
| VMA | virtual memory area | 番地の範囲ごとの記録（どのファイルの何バイト目か、権限、共有か） |
| ページキャッシュ | page cache | カーネルが持つ、ファイルの中身の写し。read・write・mmap が共有する |
| fault-around | fault-around | 1 回のフォルトで、周りのページもまとめて対応させる |
| 書き戻し | write-back | 書かれたページの中身をファイルに書くこと |
