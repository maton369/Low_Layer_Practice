# ページテーブルの入門（p18-xv6_pgtbl、02-3）

**公開の条件**: この課題は MIT 6.1810 の pgtbl lab を使います。講義の規則で解答を公開できないので、解答（USYSCALL のページ、vmprint、スーパーページの実装、問いの答え）は `labs/xv6-labs-2025/`（git 管理外）にだけ置きました。この資料に書くのは、xv6 の本・公開されている xv6 のコード・課題文で分かる原理と、Linux 側の観測だけです。

結果（2026-12-18）: `make grade` 41/41（ugetpid・print_kpgtbl・superpg・answers・usertests・time）。

## 読む順番

```
  0 docs/pgtbl_basics.md（この資料）
  1 xv6 book 3 章（講義の指定）
  2 labs/xv6-labs-2025/ の kernel/riscv.h の最後（PX・PTE2PA・PA2PTE・PTE_V など）→ kernel/memlayout.h
    → kernel/vm.c の walk・mappages・uvmunmap・uvmcopy・freewalk → kernel/kalloc.c
  3 解答（labs/ の中だけ）: kernel/vm.c・kalloc.c・proc.c・proc.h、answers-pgtbl.txt、records/pgtbltest.out
  4 examples/pagemap.c → examples/run_observe.sh（Linux での観測）
```

## 1. 同じ buf[0] を、ページテーブルの層から見る

p01 の `docs/memory_basics.md` 9 節で予告した話です。`buf[0] = 'A'` の `buf` は **仮想番地**（プログラムから見える番地）で、CPU はメモリに書く前に、それを **物理番地**（メモリの部品の中の本当の位置）に置き換えます。置き換えの表が **ページテーブル** です。

```
  プログラム                 CPU の MMU（番地を置き換える部品）           物理メモリ
  buf[0] = 'A'   va 0x2abc ─> satp が指すページテーブルを 3 段たどる ─> pa 0x86b1babc に 'A' を書く
```

- 置き換えは 4096 バイト（**ページ**）ごとです。va の下 12 ビット（0〜4095、ページの中の位置）はそのまま pa の下 12 ビットになり、上のビットだけが表で置き換わります。
- プロセスごとに別のページテーブルを持つので、同じ va 0x2abc でも、プロセスが違えば別の物理ページになります。p17 で見た「別の番地の世界」の正体がこれです。

## 2. Sv39: va の 39 ビットを 9・9・9・12 に分ける

RISC-V の Sv39 では、va の下 39 ビットを使います【仕様（xv6 book 3.1 節、kernel/vm.c の walk の上のコメント）】。

```
  ビット   38 ......... 30 | 29 ......... 21 | 20 ......... 12 | 11 ............ 0
           level 2 の添字   | level 1 の添字   | level 0 の添字   | ページの中の位置
           （9 ビット）     | （9 ビット）     | （9 ビット）     | （12 ビット）
```

9 ビットは 0〜511 なので、1 つの表は 512 個の項目（各 8 バイト）= 4096 バイト = ちょうど 1 ページです。

例を 2 つ、分けてみます（`PX(level, va)` = `(va >> (12 + 9 × level)) & 0x1ff`）。

```
  va 0x2abc（buf[0] の例）       level 2 = 0    level 1 = 0    level 0 = 2    位置 = 0xabc
  va 0x3fffffd000（USYSCALL）    level 2 = 255  level 1 = 511  level 0 = 509  位置 = 0
```

### 3 段をたどる（va 0x2abc）

```
  satp ──> level 2 の表（4096 バイト）
           [0]   V だけ ──────────> level 1 の表
                                    [0]   V だけ ──────────> level 0 の表
                                                             [2]   V R W U、PPN = 0x86b1b ──> 物理ページ 0x86b1b000
                                                                                               + 位置 0xabc
                                                                                               = pa 0x86b1babc
```

- 項目の上位のビット（PPN、物理ページ番号）が次の表か物理ページの場所、下 10 ビットが権限です（`PTE2PA` = `(pte >> 10) << 12`）。
- **R・W・X のどれもない項目は、下の段の表を指す**（葉でない）。どれかがあれば **葉**（物理ページを指す）。この区別を `freewalk` も使っています。

### 権限のビット

| ビット | 値 | 意味 | 無いと |
|---|---|---|---|
| V | 0x01 | 項目が有効 | ページフォルト（対応していない） |
| R | 0x02 | 読める | 読むとフォルト |
| W | 0x04 | 書ける | 書くとフォルト（命令のページを守る） |
| X | 0x08 | 実行できる | データを命令として実行できない |
| U | 0x10 | ユーザーモードで触れる | ユーザーは触れない（trapframe・スタックの番人のページ） |
| A | 0x40 | 参照された | ハードウェア（QEMU）が立てる |
| D | 0x80 | 書かれた | ハードウェアが立てる |

【観測（labs/ の records/pgtbltest.out）】同じプロセスのページテーブルを 2 回表示すると、間に使われたページだけ A・D が増えていました（データのページが 0x17 → 0xd7、USYSCALL のページが 0x13 → 0x53）。

## 3. 課題の 3 つ（考え方だけ）

### 3.1 システムコールを速くする（USYSCALL）

`getpid` は、ecall でカーネルに入り、trapframe に保存し…（p17 の 1 節）と、たくさんの手順を通ります。答えは自分の pid だけです。そこで、カーネルが pid を書いたページを、そのプロセスのページテーブルで **ユーザーが読むだけ** にして対応させれば、ユーザーは普通のメモリの読み出しで pid が分かります。

```
  ユーザーの番地空間（一番上）                  物理メモリ
  0x3ffffff000 TRAMPOLINE  R X（U なし）  ───> trampoline のコード（全プロセスで共有）
  0x3fffffe000 TRAPFRAME   R W（U なし）  ───> このプロセスの trapframe
  0x3fffffd000 USYSCALL    R U（W なし）  ───> このプロセス用の 1 ページ（先頭に pid）
```

- **W を付けない** のが大事です。付けると、ユーザーが pid を書き換えて嘘をつけます。
- ページの寿命は trapframe と同じです（プロセスを作るときに確保して対応させ、終わるときに対応を外して解放する）。課題文のヒントも「trapframe の扱いを参考に」です。
- Linux の **vDSO** は同じ考え方です。`clock_gettime` などを、カーネルが書いたページを読んでユーザーモードだけで済ませます【推測（Linux の vDSO のコードは読んでいない）】。

### 3.2 ページテーブルを表示する（vmprint）

`freewalk` と同じ再帰で、3 段の木の有効な項目を全部表示します。課題文の例（物理番地は実行ごとに違う）:

```
page table 0x0000000087f22000
 ..0x0000000000000000: pte 0x0000000021fc7801 pa 0x0000000087f1e000
 .. ..0x0000000000000000: pte 0x0000000021fc7401 pa 0x0000000087f1d000
 .. .. ..0x0000000000000000: pte 0x0000000021fc7c5b pa 0x0000000087f1f000
 ...
 ..0x0000003fc0000000: pte 0x0000000021fc8401 pa 0x0000000087f21000
 .. ..0x0000003fffe00000: pte 0x0000000021fc8001 pa 0x0000000087f20000
 .. .. ..0x0000003fffffd000: pte 0x0000000021fd4813 pa 0x0000000087f52000
```

- 表示する va は、上の段の添字を左にずらして足し合わせたものです（level 2 の 255 → `255 << 30` = 0x3fc0000000）。
- 小さなプロセスのページテーブルは、level 2 が 1 つ、level 1 が 2 つ、level 0 が 2 つの、5 ページで足ります。下の方（命令・データ・スタック）と上の方（USYSCALL・TRAPFRAME・TRAMPOLINE）が、それぞれ 1 つの level 0 の表に収まるからです。番地空間は 256 GB あっても、使っているところだけ表を作ります（ページテーブルが木である理由）。

### 3.3 スーパーページ（2 MB）

level 1 の項目に R・W・X を付けて **葉** にすると、その項目 1 つで 2 MB（level 0 の 512 ページ分）をまとめて対応させられます。

```
  ふつう        level 1 の項目 ──> level 0 の表 ──> 512 個の 4 KB のページ（物理的にばらばらでよい）
  スーパーページ level 1 の項目（R W U）──> 2 MB の物理メモリ（連続、2 MB の境界から始まる）
```

- **良いこと**: 表の項目が 512 分の 1 になり、TLB（置き換えの結果を覚えておく CPU の小さな表）の 1 項目で 2 MB を覆えます。大きな配列を順に触るプログラムで、TLB の外れが減ります。
- **難しいこと**（課題で扱った）:
  - 物理メモリに **2 MB の境界で連続した空き** が必要です。4 KB ずつ渡していると、空きが細切れになって見つからなくなります（p06 の断片化と同じ問題）。課題文のヒントは「起動時に 2 MB の塊をいくつか取っておく」です。
  - va → pa を求めるところは、すべて「level 1 で葉になっているか」を見なければなりません（2 MB の中の位置 = va の下 21 ビット）。
  - fork で子に写す、exit で返す、sbrk で一部だけ返す、の 3 か所で扱いを足します。一部だけ返すときは、スーパーページを 512 個の 4 KB のページに **降格**（demote）してから、その部分だけを外します。

## 4. 観測（この環境の Linux）

```sh
docker compose run --rm lab bash projects/p18-xv6_pgtbl/examples/run_observe.sh
```

```
===== 0. 透過的ヒュージページ（THP）の設定
[always] madvise never
ページの大きさ: 4096 バイト
1a mmap の直後            va 0xffff8be29000  present=0  pfn=0x0
1b buf[0] = 'A' の後       va 0xffff8be29000  present=1  pfn=0x0
2a 1000 ページを 1 バイトずつ書いた: マイナーページフォルト 489 回
2b 同じ（MADV_NOHUGEPAGE）: マイナーページフォルト 1000 回
   2a の領域: 0xffff8b838000〜0xffff8bc20000
3  2 MB の境界から 4 MB を書いた: マイナーページフォルト 2 回（4 KB のページなら 1024 回）
----- smaps のうち、4 MB を含む領域の AnonHugePages
ffff8ae00000-ffff8b200000
  Size: 4096 kB
  Rss: 4096 kB
  AnonHugePages: 4096 kB
```

### 4.1 確保しただけでは、物理ページは対応していない

【観測】`mmap` の直後は present=0、`buf[0] = 'A'` の後は present=1 でした。Linux は、確保のときは番地の範囲だけを記録し、最初に触ったときのページフォルトで物理ページを対応させます（**要求時ページング**）。xv6 の `sbrklazy` と `vmfault` が同じ考え方です。

【観測】pfn は 0 でした。`/proc/self/pagemap` は、CAP_SYS_ADMIN（管理者の権限）がないと物理ページ番号を 0 に隠します（5 節のコード）【仕様（Linux 7.0 の fs/proc/task_mmu.c）】。

### 4.2 1000 ページなのに、フォルトが 489 回

【観測】同じ 1000 ページを書いて、2a は 489 回、THP を使わないと伝えた 2b は 1000 回でした。

2a の領域（0xffff8b838000〜0xffff8bc20000、約 3.9 MB）の中には、2 MB の境界から始まる 2 MB（0xffff8ba00000〜0xffff8bc00000）が 1 つだけ丸ごと入っています。THP の設定が `always` なので、そこは 1 回のフォルトで 2 MB（512 ページ）がまとめて対応したと考えると、

```
  1000 − 512 = 488 回（4 KB ずつ）+ 1 回（2 MB をまとめて）= 489 回
```

と数が合います【推測（数の一致による。2a の各ページの対応の段は確かめていない）】。xv6 の課題の「sbrk の範囲に、2 MB の境界でそろった 2 MB があればスーパーページにする」と同じ判断を、Linux はフォルトのときにしています。

### 4.3 2 MB の境界にそろえた 4 MB

【観測】フォルトは 2 回（4 KB なら 1024 回）、smaps の `AnonHugePages: 4096 kB` で、4 MB 全部が 2 MB のページ 2 つで対応していました。

【環境】この Docker の VM（linuxkit、arm64）の値です。ページの大きさ（arm64 は 4 KB・16 KB・64 KB を選べる）と THP の設定は、カーネルの作り方と設定で変わります。macOS 上のこの VM の TLB の外れの回数は測っていません（perf の TLB のイベントがこの VM で使えるかは未確認）。

## 5. 実物を読む（Linux の pagemap）

Linux 7.0 の `fs/proc/task_mmu.c`（3395 行。取得は `examples/run_observe.sh` の 4）。4 節で使った `/proc/self/pagemap` を読むと、カーネルの中でここが動きます。

物理番地を隠す理由:

```c
	/* do not disclose physical addresses: attack vector */
	pm.show_pfn = file_ns_capable(file, &init_user_ns, CAP_SYS_ADMIN);
```

ふつうの 4 KB のページ:

```c
	if (pte_present(pte)) {
		if (pm->show_pfn)
			frame = pte_pfn(pte);
		flags |= PM_PRESENT;
```

2 MB のページ（THP）。level 1 にあたる段（arm64 の Linux では PMD）で葉になっているとき:

```c
static int pagemap_pmd_range(pmd_t *pmdp, unsigned long addr, unsigned long end,
			     struct mm_walk *walk)
{
	...
	ptl = pmd_trans_huge_lock(pmdp, vma);
	if (ptl) {
		err = pagemap_pmd_range_thp(pmdp, addr, end, vma, pm);
```

```c
	unsigned int idx = (addr & ~PMD_MASK) >> PAGE_SHIFT;
	...
	if (pmd_present(pmd)) {
		...
		if (pm->show_pfn)
			frame = pmd_pfn(pmd) + idx;
```

| | xv6（Sv39） | Linux（arm64、この環境） |
|---|---|---|
| 段の数 | 3（level 2・1・0） | va が 48 ビットなので 4 段（PGD・PUD・PMD・PTE）【推測（4 KB のページで 48 ビットの va の既定の構成。この VM の設定は確かめていない）】 |
| 2 MB をまとめる段 | level 1 の葉 | PMD の葉（`pmd_trans_huge`） |
| 2 MB の中の 4 KB の位置 | va の 12〜20 ビット | `idx = (addr & ~PMD_MASK) >> PAGE_SHIFT` |
| 物理ページ番号 | `PTE2PA(pte) >> 12` | `pmd_pfn(pmd) + idx` |

- 2 MB の中の位置を足して 4 KB の番号を出す、という計算は、スーパーページの va → pa を求めるときと同じです。
- 「物理番地を教えると攻撃に使われる」は、Rowhammer（メモリの隣の行を叩いてビットを反転させる攻撃）で、狙う物理番地を知るのに pagemap が使われたことへの対策です【推測（コメントは「attack vector」とだけ書いている。どの攻撃かは、この版のコードからは確かめていない）】。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| 仮想番地・物理番地 | virtual / physical address | プログラムから見える番地と、メモリの部品の中の本当の位置 |
| ページテーブル | page table | 仮想ページ → 物理ページの置き換えの表。木の形 |
| ページテーブルの項目 | PTE (page table entry) | 1 つの置き換え。物理ページ番号と権限のビット |
| MMU | memory management unit | 番地の置き換えをする CPU の部品 |
| TLB | translation lookaside buffer | 置き換えの結果を覚えておく CPU の小さな表 |
| スーパーページ・ヒュージページ | superpage / huge page | 上の段の項目 1 つで、大きな範囲（2 MB など）をまとめて対応させる |
| THP | transparent huge pages | Linux が、プログラムに頼まれなくてもヒュージページを使う仕組み |
| 要求時ページング | demand paging | 触ったときに初めて物理ページを対応させる |
| 降格 | demotion | スーパーページを小さなページに分ける |
