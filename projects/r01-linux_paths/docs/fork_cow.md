# fork と COW（r01）

`fork()` が子のメモリをどう作り、書き込んだときに何が起きるかを辿ります。行番号は Linux v7.3 です。p20 で、xv6 に COW を自作しました。ここでは、実際のカーネルの形と比べます。

## 1. 経路

**fork**:

| 段 | ファイル:行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | `kernel/fork.c:2862` | `SYSCALL_DEFINE0(fork)` | （glibc の `fork()` は、実際は `clone` を呼ぶ。【観測】ftrace では `__do_sys_clone` から入った） |
| 2 | `fork.c:2727` | `kernel_clone()` | 2781 行 `copy_process`、2812 行 `wake_up_new_task` |
| 3 | `fork.c:2021` | `copy_process()` | タスクの構造体を作り、ファイル・シグナル・メモリなどを写す。2321 行 `copy_mm` |
| 4 | `fork.c:1568` → 1527 | `copy_mm()` → `dup_mm()` | 新しい `mm_struct`（アドレス空間）を作り、1543 行 `dup_mmap` |
| 5 | `mm/mmap.c:1708` | `dup_mmap()` | 親の VMA（連続した仮想アドレスの範囲）を 1 つずつ写し、1819 行で `copy_page_range` |
| 6 | `mm/memory.c:1589` → 1306 → 1211 | `copy_page_range()` → `copy_pte_range()` → `copy_present_ptes()` | ページ表を下りて、PTE（ページ表の行）を写す |
| 7 | `memory.c:1161` | `__copy_present_ptes()` | **1190〜1192 行: COW の対象で書き込みできる行なら、親の行も子の行も、書き込み禁止にする**（物理ページは写さない） |
| 8 | `kernel/sched/core.c:4964` | `wake_up_new_task()` | 子を実行の待ち行列に入れる（4986 行 `activate_task`） |

**書き込み**（fork の後に、どちらかが書く）:

| 段 | ファイル:行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | `arch/arm64/kernel/entry-common.c:779` → 568 | `el0_da()` | 利用者のデータのアクセスで例外（書き込み禁止のページへの書き込み） |
| 2 | `arch/arm64/mm/fault.c:984` | `do_mem_abort()` | 例外の理由で表（917 行 `fault_info[]`）を引く。「level 3 permission fault」（933 行）→ `do_page_fault` |
| 3 | `fault.c:605` | `do_page_fault()` | 649〜651 行: 書き込みなら `VM_WRITE` を求める。713 行（VMA の錠）か 756 行で `handle_mm_fault` |
| 4 | `mm/memory.c:6841` → 6604 → 6514 | `handle_mm_fault()` → `__handle_mm_fault()` → `handle_pte_fault()` | 6580〜6582 行: 書き込みで、行が書き込み禁止なら `do_wp_page` |
| 5 | `memory.c:4380` | `do_wp_page()` | 4450〜4459 行: 匿名のページで、使っているのが自分だけなら `wp_page_reuse`（写さない）。そうでなければ `wp_page_copy` |
| 6a | `memory.c:3891` | `wp_page_reuse()` | 行を書き込みできるようにするだけ |
| 6b | `memory.c:3985` | `wp_page_copy()` | 新しいページを割り当て、4014 行で中身を写し、4074 行で逆引きに登録し、行を新しいページに向ける |

**自分だけか**の判定（`memory.c:4313` `wp_can_reuse_anon_folio()`）: folio の参照の数が 1 のときだけ使い回します（4330・4338・4344 行）。LRU のキャッシュ（ページを LRU の一覧に足す前に CPU ごとにためる入れ物）が参照を持っているかもしれないので、`lru_add_drain()` で今の CPU の分を片付けてから数え直します。コメントによると、ほかの CPU の分は簡単には片付けられません。

## 2. 簡略化した流れと図

```
fork の中の copy_page_range（各 VMA について）:              // memory.c:1589
    各 PTE について:
        if 物理ページがある:                                 // copy_present_ptes
            if private な書き込みできる範囲で、行が書き込み可:  // 1190
                親の行を書き込み禁止にする                     // 1191 wrprotect_ptes
                子の行も書き込み禁止にする                     // 1192
            子の行 = 親と同じ物理ページ。参照の数 +1

do_wp_page（書き込み禁止の行への書き込み）:                  // memory.c:4380
    if 匿名のページで、参照が自分だけ:
        行を書き込み可にする（写さない）                     // wp_page_reuse
    else:
        新しいページを割り当てて写し、行を向け直す           // wp_page_copy
        元のページの参照の数 −1
```

`examples/cow_demo.c` の例（PFN の値は、1 回の実行の例）【観測】:

```
                    親の PTE                       子の PTE                     物理ページ（参照の数）
  ───────────────   ───────────────────────────   ──────────────────────────   ──────────────────────
  ① 親が書いた       → 0x22fead  書き込み可                                     0x22fead（1）
  ② fork の後        → 0x22fead  書き込み禁止       → 0x22fead  書き込み禁止      0x22fead（2）
  ③ 子が書いた       → 0x22fead  書き込み禁止       → 0x2503d5  書き込み可        0x22fead（1）、0x2503d5（1）
                                                    （do_wp_page → wp_page_copy）
  ④ 子が終わり、     → 0x22fead  書き込み可                                     0x22fead（1）
     親が書いた        （do_wp_page → wp_page_reuse）
```

## 3. データ構造・計算量

- **VMA**（`vm_area_struct`）: 連続した仮想アドレスの範囲と、その属性（読み書き・private か shared か・ファイルか匿名か）。プロセスごとに木で持ちます。
- **ページ表**: arm64 は 4 段（4 KiB のページで、48 ビットの仮想アドレスの場合）【環境】。xv6 の RISC-V Sv39 は 3 段。
- **folio の参照の数**（refcount）と、マップの数（mapcount）。COW の判定に使う。

| 操作 | 計算量 |
|---|---|
| fork（Linux） | 親の**使っているページの PTE の数**に比例（物理ページの中身は写さない） |
| fork（xv6 の `uvmcopy`） | 親のメモリの**バイト数**に比例（全ページを `kalloc` して `memmove`） |
| 書き込み 1 回目の COW | 1 ページを写す（4 KiB）＋ TLB の掃除 |

## 4. CPU・並行性

- **TLB**: 親の行を書き込み禁止にしたら、親の CPU の TLB（アドレスの変換のキャッシュ）に残った「書き込み可」を消す必要があります。fork の中でまとめて消します【推測（TLB の掃除の位置は読んでいない）】。
- **錠**: v7.3 のページフォルトは、まず VMA ごとの錠（`FAULT_FLAG_VMA_LOCK`、fault.c:713）で処理を試み、だめならアドレス空間全体の錠（`mmap_lock`、756 行）で試します。多くのスレッドが別々の場所でページフォルトを起こしても、取り合いが減ります。
- **2 つのプロセスが同時に書く**: 片方が写している間、もう片方はページ表の行の錠（`vmf->ptl`）で待ちます。`handle_pte_fault` は、錠を取った後に「行が変わっていないか」（`pte_same`、6576 行）を確かめ、変わっていればやり直します。

## 5. 観測

`run_observe.sh` の 3 節（7.0.14-linuxkit）【観測】:

- fork の区切りの後に、`kernel_clone` → `copy_process` → `dup_mmap` → `copy_page_range`（18 回）→ `wake_up_new_task`。`copy_page_range` は、VMA ごとに呼ばれます【推測: 18 は cow_demo の VMA の数に近いが、`/proc/<pid>/maps` と照らしていない】。
- `do_wp_page` は、区切りの間で、fork から子の書き込みまでに 10 回、子の書き込みで 2 回、親の書き込みで 10 回。【推測】`cow_demo` のページ（1 回）のほかに、スタックや stdio のバッファなど、fork で書き込み禁止になったほかのページへの書き込みも数えている。`wp_page_copy`・`wp_page_reuse` は記録できない（埋め込まれている）ので、どちらになったかは PFN で確かめた。
- PFN: ② で親と同じ、③ で変わる、④ で変わらない（使い回し）。

**一度だけ、④ で親も写された**: 最初の観測では、④ の PFN が変わりました（copied）。その後、固定しない・CPU 0 に固定する・ftrace を動かす、のどの条件でも、合わせて 400 回以上 ④ は使い回されました。

- 【推測】1 節のとおり、参照の数がちょうど 1 でないと写されます。ほかの CPU の LRU のキャッシュが参照を持っていた、などで、まれに 2 以上に見えたのかもしれません。確かめていません。
- 写しても、正しさは変わりません（無駄な 1 ページの写しが増えるだけ）。使い回しは、最適化です。

## 6. なぜこの形か・トレードオフ

- **fork の直後に exec することが多い**: シェルは fork してすぐ別のプログラムを exec します。全部を写すと、すぐ捨てるメモリを写すことになります。COW は、写すのを書いたときまで遅らせ、書かなかったページは写しません。
- **代わりに起きること**: fork の後に書くたびに、ページフォルトと 1 ページの写しが起きます。例えば Redis の RDB の保存（r11）は、fork した子が保存している間に、親が書いたページだけが写されるので、メモリが増えます。
- **使い回しの判定は、慎重な側に倒す**: 判定が「自分だけ」と誤ると、別のプロセスのメモリを書き換えてしまいます（安全の問題）。そのため、参照の数で厳しく判定し、迷ったら写します。過去には、この判定の誤りが脆弱性になったことがあります（v 系列の候補）【未確認: 具体の CVE は調べていない】。

## 7. xv6 との対応

| xv6 | Linux v7.3 |
|---|---|
| `proc.c:259` `kfork` → 271 行 `uvmcopy` | `fork.c:2727` `kernel_clone` → `copy_process` → `dup_mmap` |
| `vm.c:299` `uvmcopy`: 全ページを `kalloc` して `memmove` | `copy_page_range`: PTE だけ写し、両方を書き込み禁止 |
| p20 の自作: `usertrap` でページフォルトを見て、参照の数が 1 なら書き込み可、そうでなければ写す | `do_wp_page` → `wp_can_reuse_anon_folio` → `wp_page_reuse` / `wp_page_copy`（同じ考え方） |
| `trap.c:71` → `vm.c:459` `vmfault`（遅れた割り当て） | `handle_mm_fault` が、匿名・ファイル・COW・スワップに分ける |

## 参考

- Linux v7.3: `kernel/fork.c`、`mm/mmap.c`、`mm/memory.c`、`arch/arm64/mm/fault.c`、`arch/arm64/kernel/entry-common.c`
- man `fork(2)`、`proc(5)` の `/proc/[pid]/pagemap`
- p20 の資料（xv6 の COW）
