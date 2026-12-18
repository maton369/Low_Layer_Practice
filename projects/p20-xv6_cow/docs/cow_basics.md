# コピーオンライトの fork の入門（p20-xv6_cow、02-5）

**公開の条件**: この課題は MIT 6.1810 の cow lab を使います。講義の規則で解答を公開できないので、解答（参照の数、COW の印、写す処理）は `labs/xv6-labs-2025/`（git 管理外）にだけ置きました。この資料に書くのは、xv6 の本・公開されている xv6 のコード・課題文で分かる原理と、Linux 側の観測だけです。

結果（2026-12-18）: `make grade` 130/130（cowtest の simple・three・file・forkfork、usertests の copyin・copyout・全部、time）。

## 読む順番

```
  0 docs/cow_basics.md（この資料）
  1 xv6 book 4.6 節（ページフォルト）、3 章（ページテーブル。p18）
  2 labs/xv6-labs-2025/ の kernel/vm.c の uvmcopy・vmfault・copyout → kernel/kalloc.c → kernel/trap.c の usertrap（scause 13・15）
  3 解答（labs/ の中だけ）: kernel/kalloc.c・vm.c・riscv.h、records/cowtest.out
  4 examples/cow.c → examples/run_observe.sh（Linux での観測）
```

## 1. 何を解決するか

xv6 の元の `fork` は、親のユーザーのメモリを全部写します（`uvmcopy` が、ページごとに `kalloc` して `memmove`）。しかし、fork の後の子は、たいていすぐ `exec` して、写したメモリを捨てます（p07 の pipex、シェル）。写す時間もメモリも無駄です。

課題文の `simple` のテストは、空きのメモリの半分より多くを確保してから fork します。全部を写す fork では、メモリが足りずに失敗します。

**コピーオンライト**（COW）: fork では写さずに、親と子で同じ物理ページを共有し、どちらかが **書こうとしたときに初めて** そのページだけを写します。

## 2. 仕組み（課題文の計画）

```
  fork の直後
    親の項目  V R U COW ─┐
                         ├──> 物理ページ（参照の数 2）
    子の項目  V R U COW ─┘
    （W を外したので、どちらが書いてもページフォルトになる）

  子が書く → ページフォルト（scause 15 = 書き込み）→ カーネルが写す
    親の項目  V R U COW ───> 元の物理ページ（参照の数 1）
    子の項目  V R W U   ───> 新しい物理ページ（中身は写し、参照の数 1）

  その後、親が書く → ページフォルト → 参照の数が 1（自分だけ）なので、写さずに W を戻すだけ
    親の項目  V R W U   ───> 元の物理ページ
```

必要な部品は 4 つです。

| 部品 | 役割 | なぜ必要か |
|---|---|---|
| W を外して共有する（fork） | 写さずに対応させる | 書いたときにフォルトさせ、そこで写すため |
| COW の印（PTE の RSW ビット） | 「本当は書けるページ」と「もともと読むだけのページ」を区別する | 命令のページに書いたプロセスは、写さずに殺す必要があるため |
| 物理ページの参照の数 | いくつの項目がそのページを指しているか | 最後の 1 つが外れたときだけ、空きに戻すため |
| フォルトの処理と copyout | 写して、書けるページにする | ユーザーが書くときも、カーネルがユーザーに書くとき（`read` の結果など）も、共有相手を書き換えないため |

### RSW ビット

RISC-V の PTE の 8〜9 ビット目は、**ソフトウェアが自由に使ってよい**（RSW = reserved for software）ビットです。ハードウェアは見ません【仕様（RISC-V の特権仕様。課題文のヒント）】。ここに COW の印を置けば、表を別に持たなくて済みます。

### 気をつける点

- **copyout**: カーネルはユーザーのページに、ページテーブルを引いた物理番地で直接書きます（ページフォルトは起きない）。そのため、COW のページかどうかを自分で確かめて、先に写す必要があります（usertests の copyout が確かめる）。
- **写す順番**: 新しいページに写し終えてから、古いページの参照を手放します。先に手放すと、相手も同時に手放して数が 0 になり、写す前に空きに戻されてしまうことがあります。
- **メモリが足りないとき**: 書いた時点で写すページが取れなければ、そのプロセスを殺します（課題文のヒント）。fork が成功したのに、後で書いたときに失敗する、というのが COW の代わりに引き受ける性質です。Linux ではこれが OOM killer（メモリが尽きたときにプロセスを選んで殺す仕組み）につながります【推測（Linux の OOM の処理は読んでいない）】。
- **TLB**: 親の項目から W を外したら、CPU が覚えている「書ける」の記憶（TLB）も捨てさせる必要があります。xv6 は、ユーザーに戻るたびに `sfence.vma` で TLB を捨てるので、追加の処理は要りません【仕様（kernel/trampoline.S の userret）】。

## 3. 観測（この環境の Linux）

```sh
docker compose run --rm lab bash projects/p20-xv6_cow/examples/run_observe.sh
```

64 MB（16384 ページ）を書いておいてから fork します。2 MB のページ（p18 の THP）を使わないよう `MADV_NOHUGEPAGE` を付けています。

```
64 MB（16384 ページ）を書いた（47.6 ms。最初の書き込みなので、ページの確保とフォルトを含む）後に fork する
子:  全ページを読む  フォルト 16384 回
子:  全ページに書く  フォルト 16391 回、55.4 ms（写す）
親:  fork にかかった時間 0.99 ms（中身は写さず、ページテーブルだけを写す）
親:  子の終了後に全ページに書く  フォルト 16384 回、19.7 ms、pgreuse +16384（写さずに戻した）
親:  もう一度書く  フォルト 0 回（もう書けるページなので、フォルトしない）
```

- 【観測】fork は 0.99 ms でした。64 MB を初めて書くのに 47.6 ms かかったのと比べて、ずっと短い時間です。中身ではなく、ページテーブル（16384 項目）だけを写したからです。
- 【観測】子が全ページに書くと、ページごとに 1 回フォルトし、55.4 ms かかりました。ここで初めて写しています（xv6 の解答の例 1 にあたる）。16384 より 7 回多いのは、printf などのほかのページの分と考えられます【推測】。
- 【観測】子が終わった後に親が書くと、ページごとに 1 回フォルトしましたが、`/proc/vmstat` の `pgreuse`（写さずにそのまま使った回数）がちょうど 16384 増えました。親の項目も fork で W を外されていて、子が終わって参照の数が 1 に戻ったので、写さずに W を戻しただけです（xv6 の解答の例 2 にあたる）。かかった時間は、子の 55.4 ms に対し 19.7 ms でした。差は、写す処理（4 KB の memmove と kalloc）の分と考えられます【推測】。
- 【観測】予想外: **子は読むだけでも 16384 回フォルトしました**。5 節のコードでは、fork は子の項目を `pte_mkold`（「まだ参照されていない」の印。p18 の A ビットにあたる）にして写しています。arm64 で、ハードウェアが A ビット（arm64 の名前は AF）を自動で立てない場合は、印のないページを初めて触ったときにフォルトし、カーネルが印を立てる、という仕組みになります。この環境の CPU（M4 上の VM）は、AF を自動で立てていないと考えられます【推測（CPU の機能の有無、FEAT_HAFDBS は確かめていない）】。

## 4. 実物を読む（Linux の fork と、書き込みのフォルト）

Linux 7.0 の `mm/memory.c`（7493 行。取得は `examples/run_observe.sh` の 2）。

fork で項目を写すところ（xv6 の uvmcopy にあたる）:

```c
	/* If it's a COW mapping, write protect it both processes. */
	if (is_cow_mapping(src_vma->vm_flags) && pte_write(pte)) {
		wrprotect_ptes(src_mm, addr, src_pte, nr);
		pte = pte_wrprotect(pte);
	}
	...
	pte = pte_mkold(pte);
	...
	set_ptes(dst_vma->vm_mm, addr, dst_pte, pte, nr);
```

書き込みのフォルトで、そのまま使うか写すかを決めるところ（xv6 の解答の例 1・例 2 の分かれ道にあたる）:

```c
	if (folio && folio_test_anon(folio) &&
	    (PageAnonExclusive(vmf->page) || wp_can_reuse_anon_folio(folio, vma))) {
		...
		wp_page_reuse(vmf, folio);
		...
	}
	...
	return wp_page_copy(vmf);
```

```c
static bool wp_can_reuse_anon_folio(struct folio *folio,
				    struct vm_area_struct *vma)
{
	...
	if (!folio_trylock(folio))
		return false;
	if (folio_test_swapcache(folio))
		folio_free_swap(folio);
	if (folio_test_ksm(folio) || folio_ref_count(folio) != 1) {
		folio_unlock(folio);
		return false;
	}
	/*
	 * Ok, we've got the only folio reference from our mapping
	 * and the folio is locked, it's dark out, and we're wearing
	 * sunglasses. Hit it.
	 */
```

`wp_page_reuse` は、`count_vm_event(PGREUSE)` で、3 節で見た `pgreuse` を 1 増やします。

| | xv6 の課題 | Linux |
|---|---|---|
| fork で写すもの | ページテーブルの項目だけ（W を外す） | 同じ（`wrprotect_ptes`）。子の項目は「未参照」にする |
| COW の印 | PTE の RSW ビット | VMA（番地の範囲ごとの記録）の `is_cow_mapping`（私的で書ける範囲か）で判断【推測（PTE に印を置かない理由は読んでいない）】 |
| 参照の数 | 自分で作った配列（物理番地 / 4096） | `struct folio`（ページの記録）の `folio_ref_count` |
| 自分だけなら写さない | 参照の数が 1 なら W を戻す | `folio_ref_count(folio) != 1` でなければ `wp_page_reuse` |
| 写す | kalloc・memmove・古いページを手放す | `wp_page_copy` |

- Linux の判断は、参照の数だけでなく、KSM（同じ中身のページを統合する仕組み）、スワップのキャッシュ、ロックが取れるかも見ています。「数が 1 なら自分だけ」という考え方は同じですが、本物の OS では、ページを指すものがページテーブル以外にもあります。
- 2 MB のページ（`folio_test_large`）は、別の関数（`__wp_can_reuse_large_anon_folio`）で判断します。p18 の課題で、スーパーページの扱いが別に必要だったのと同じです。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| コピーオンライト | copy-on-write (COW) | 共有しておき、書くときに初めて写す |
| 参照の数 | reference count | 物理ページを指している項目の数。0 で空きに戻す |
| RSW | reserved for software | PTE の中の、OS が自由に使えるビット |
| ページフォルト | page fault | 対応がない、または権限が足りない番地に触ったときの例外（RISC-V の scause 12・13・15） |
| OOM killer | out-of-memory killer | Linux で、メモリが尽きたときにプロセスを選んで殺す仕組み |
| アクセスフラグ | access flag (AF) | arm64 の、ページが参照されたことを示すビット（RISC-V の A） |
