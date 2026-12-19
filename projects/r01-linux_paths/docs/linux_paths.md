# Linux カーネルの処理経路（r01）

xv6（p17〜p24）で学んだ「システムコール・ファイルの読み込み・眠りと目覚め・fork・スケジューラ」が、実際の Linux でどうなっているかを、4 つの経路で辿ります。

- 読んだ版: Linux **v7.3**（arm64）。行番号は、すべてこの版のものです。
- 観測: Docker Desktop の Linux VM（**7.0.14-linuxkit**、arm64）の ftrace。
- 比べた xv6: `labs/xv6-riscv`（コミット fa2ddcb）。

## 読む順番

```
  0 docs/linux_paths.md（この資料。入口と全体の対応表）
  1 docs/read.md       read(2) とページキャッシュ
  2 docs/epoll.md      epoll と待ち行列
  3 docs/fork_cow.md   fork とページフォルト（COW）
  4 docs/sched.md      EEVDF
  5 examples/run_observe.sh（観測）と、その出力
  前提: p17〜p24（xv6）、p26（イベントループ）、p20（COW を自作した）、v00 の記述の印
```

## 1. ソフトウェアの目的と全体の形

カーネルは、プロセスに CPU・メモリ・ファイル・ネットワークを分け与え、互いに守ります。プロセスは、システムコールでカーネルに頼みます。

```
  ユーザー空間     dd・epoll_demo・cow_demo                       （EL0）
  ────────────── svc 命令 ─────────── 例外（ページフォルト）────────
  カーネル         入口（arch/arm64）                              （EL1）
                     │
          ┌──────────┼──────────────┬─────────────────┐
          ▼          ▼              ▼                 ▼
        VFS        epoll          プロセス           メモリ
      （fs/）     （fs/eventpoll） （kernel/fork.c）  （mm/）
          │                         │                 │
      ページキャッシュ（mm/filemap.c）   スケジューラ（kernel/sched/）
          │
      ext4 → ブロック層 → ドライバー → ディスク
```

- 言語: C が中心。入口と、タスクの切り替えのレジスタの保存は、アセンブリ（`arch/arm64/kernel/entry.S`）。
- 外部のライブラリは使いません。標準の C ライブラリも使わず、必要なもの（文字列・リスト・木）はカーネルの中にあります。

## 2. システムコールの入口（4 つの経路で共通）

**arm64 の流れ**【観測（v7.3 を読んだ）】:

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| 1 | `arch/arm64/kernel/entry.S:590`（`entry_handler 0, t, 64, sync`）、564（マクロ） | `svc` 命令で EL1 に入る。例外のベクタから、レジスタを `pt_regs` に保存して C へ |
| 2 | `arch/arm64/kernel/entry-common.c:771` `el0t_64_sync_handler()` | 例外の理由（ESR の EC）で分ける。776 行 `ESR_ELx_EC_SVC64` → システムコール、779 行 `ESR_ELx_EC_DABT_LOW` → データのページフォルト |
| 3 | `entry-common.c:752` `el0_svc()` → `arch/arm64/kernel/syscall.c:138` `do_el0_svc()` → 62 行 `el0_svc_common()` | |
| 4 | `syscall.c:38` `invoke_syscall()` | 48 行 `syscall_table[array_index_nospec(scno, sc_nr)]` で表から関数を選び、49 行で呼ぶ |

- **`array_index_nospec`**: 番号が表の範囲外のときに、CPU の投機的な実行（Spectre v1）で範囲外を読まないための仕掛けです【簡略化】。xv6 の `syscalls[num]()` にはありません。
- 【観測】入口の `el0_svc` は、ftrace で記録できませんでした（7.0 の `available_filter_functions` に無い）。`do_el0_svc`・`invoke_syscall` は記録できます。【推測】入口の処理は `noinstr`（計測の仕掛けを入れない）の印が付いているためです。

**xv6 との対応**: xv6 は `trampoline.S:21` `uservec` → `trap.c:38` `usertrap()`（54 行 `r_scause() == 8` でシステムコール）→ `syscall.c:137` `syscall()`（146 行 `syscalls[num]()`）。段の数は違いますが、「レジスタを保存 → 例外の理由で分ける → 番号で表を引く」の形は同じです。

## 3. 4 つの経路の要約

| 経路 | 入口 | 中心の関数 | 中心のデータ構造 | 資料 |
|---|---|---|---|---|
| read | `fs/read_write.c:723` `SYSCALL_DEFINE3(read)` | `mm/filemap.c:2787` `filemap_read()` | ファイルごとの xarray（`address_space.i_pages`）に並んだ folio | `read.md` |
| epoll | `fs/eventpoll.c:2832` `SYSCALL_DEFINE4(epoll_wait)` | `eventpoll.c:2255` `ep_poll()`、1491 行 `ep_poll_callback()` | 赤黒木（監視する fd）、準備のできた一覧（`rdllist`）、待ち行列 | `epoll.md` |
| fork と COW | `kernel/fork.c:2862` `SYSCALL_DEFINE0(fork)` | `mm/memory.c:1161` `__copy_present_ptes()`、4380 行 `do_wp_page()` | ページ表（PTE）、folio の参照の数 | `fork_cow.md` |
| スケジューラ | `kernel/sched/core.c:7366` `schedule()` | `kernel/sched/fair.c:1187` `pick_eevdf()` | 締め切りの順の赤黒木（最小の vruntime で拡張） | `sched.md` |

## 4. xv6 との対応表

| 仕組み | xv6（ファイル:行） | Linux v7.3（ファイル:行） | 大きくなった理由 |
|---|---|---|---|
| システムコールの表 | `syscall.c:146` `syscalls[num]()` | `arch/arm64/kernel/syscall.c:48` | 投機の対策、トレース・seccomp の差し込み |
| read の入口 | `sysfile.c:69` `sys_read` → `file.c:108` `fileread` | `read_write.c:723` → 705 `ksys_read` → 554 `vfs_read` | ファイルの種類ごとの `f_op->read_iter`（493 行） |
| ファイルの中身 | `fs.c:510` `readi` → `bio.c:92` `bread` | `filemap.c:2787` `filemap_read` | 固定の数のバッファ → メモリの空きいっぱいまでのページキャッシュ |
| キャッシュの探し方 | `bio.c:58` `bget`（一覧を順に探す） | `filemap.c:2469` `filemap_get_read_batch`（xarray を RCU で読む） | 数百万ページを、錠なしで並行に探す |
| ディスクから読む | `bio.c:98` `virtio_disk_rw`（1 ブロックを読み終えるまで眠る） | `readahead.c:577` `page_cache_sync_ra` → `fs/ext4/readpage.c:342` `ext4_readahead` | 先読みで、まとめて非同期に読む |
| 眠りと目覚め | `proc.c:547` `sleep_prepare`・562 `sleep`・576 `wakeup(chan)`（全プロセスを順に見る） | 待ち行列（`wait_queue_head_t`）。`eventpoll.c:2341` で入り、`__wake_up_common` が呼び戻しを順に呼ぶ | 待つ人だけの一覧。起こされたときに関数を呼べる |
| 多くの fd を待つ | なし（パイプの `piperead` は 1 つだけ待つ） | `eventpoll.c` 全体 | 登録は 1 回、待つたびに全部を調べない |
| fork のメモリ | `proc.c:271` → `vm.c:299` `uvmcopy`（全ページを `kalloc` して写す） | `mm/mmap.c:1708` `dup_mmap` → `memory.c:1589` `copy_page_range`（ページ表だけ写す） | 写すのを、書いたときまで遅らせる（COW） |
| ページフォルト | `trap.c:71` → `vm.c:459` `vmfault`（遅れた割り当て） | `arch/arm64/mm/fault.c:605` `do_page_fault` → `memory.c:6841` `handle_mm_fault` | 種類（匿名・ファイル・COW・スワップ）ごとに分ける |
| スケジューラ | `proc.c:429` `scheduler`（表を順に見て最初の RUNNABLE） | `core.c:7111` `__schedule` → `fair.c:1187` `pick_eevdf` | 重み（nice）に比例した公平さと、締め切りによる遅延の上限 |
| タスクの切り替え | `swtch.S:9` `swtch` | `core.c:5474` `context_switch` → `entry.S:817` `cpu_switch_to` | アドレス空間の切り替え（5512 行 `switch_mm_irqs_off`）を分けた |

**新しい xv6 の `sleep` が 2 段になっている**: `sleep_prepare(chan)` で待つ相手を登録し、`sleep()` で「その間に起こされていなければ眠る」。Linux の `ep_poll` の「状態を TASK_INTERRUPTIBLE にする → 錠の中で条件を確かめる → 待ち行列に入る → 眠る」（`eventpoll.c:2330〜2350`）と同じく、「確かめてから眠るまでの間に起こされる」取りこぼしを防ぐ形です【観測（両方を読んだ）】。

## 5. 観測のまとめ

`examples/run_observe.sh` の出力から（2026-12-19、7.0.14-linuxkit）【観測】:

| 経路 | 見えたこと |
|---|---|
| read | キャッシュを捨てた後の 1 回目だけ、`page_cache_sync_ra` → `read_pages` → `ext4_readahead` が 1 回ずつ呼ばれた。2 回目には出ない。4096 バイトを読んだ後、4 ページがキャッシュに入っていた |
| epoll | `ep_ptable_queue_proc`（`pipe_poll` から）→ `do_epoll_wait` → `schedule_hrtimeout_range`（眠る）→ 子の `ep_poll_callback`（`__wake_up_common` から）→ 親の `ep_send_events`。203 ms 待った |
| fork と COW | fork で `copy_page_range` が 18 回（`dup_mmap` から）。物理ページの番号は、fork の直後に親子で同じ、子が書くと変わり、子が終わった後に親が書いても変わらない（400 回以上の実行で、1 回だけ親も写された。`fork_cow.md` 5 節） |
| スケジューラ | 1 つの CPU で nice 0 と nice 5 を回すと、CPU の時間は 75.3% : 24.7%。重み 1024 : 335 から計算した値と一致 |

**記録できなかった関数**: 読んだ 48 個のうち 15 個（`ep_poll`・`wp_page_copy`・`__schedule`・`el0_svc` など）。【推測】`static` で呼び出し元に埋め込まれた（inline）か、`noinstr`・`notrace` の印で外されているためです。ftrace で見えないことは、その関数が無いことを意味しません。

## 6. この課題の 18 項目（計画 §8.7）の場所

| 項目 | 場所 |
|---|---|
| 1 目的、2 アーキテクチャ、3 言語 | この資料の 1 節 |
| 4 リポジトリ、5 版 | `SUBJECT.md`、`scripts/fetch_oss.sh` |
| 6 ファイル・関数、7 呼び出しの経路 | 2〜4 節と、各経路の資料の「経路」の表 |
| 8 簡略化した実装 | 各経路の資料の「簡略化した流れ」 |
| 9 図、10 データ構造、11 計算量 | 各経路の資料 |
| 12 OS・CPU との関係、13 並行性 | 各経路の資料の「CPU・並行性」 |
| 14 選ばれた理由、15 トレードオフ | 各経路の資料の「なぜこの形か」 |
| 16 外部と自前の境界 | この資料の 1 節（外部のライブラリは無い） |
| 17 既存の課題との対応 | 4 節の表 |
| 18 参考の文献 | 各経路の資料の末尾 |

## 確かめていないこと

- 読んだ v7.3 と、観測した 7.0.14 の差。観測に使った関数の名前が 7.0 にもあることは確かめたが、中身の差は読んでいない。
- 記録できなかった 15 個の関数が、埋め込まれたのか、印で外されたのかの区別（`nm` などで VM のカーネルを調べていない）。
- ftrace の PID の絞り込みが、記録を始める前に書くと効かなかった理由（`run_observe.sh` の注記）。
