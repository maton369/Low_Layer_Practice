# epoll と待ち行列（r01）

`epoll_ctl` で fd を登録し、`epoll_wait` で眠っているプロセスが、どうやって起こされるかを辿ります。行番号は Linux v7.3 の `fs/eventpoll.c` です。p26（イベントループ）で epoll を使う側を書きました。ここでは、カーネルの中を読みます。

## 1. データ構造

| 構造体 | 行 | 役割 |
|---|---|---|
| `struct eventpoll` | 295 | epoll のインスタンス 1 つ（`epoll_create1` で作る fd の中身）。`rbr`（監視する fd の赤黒木）、`rdllist`（準備のできた fd の一覧）、`wq`（`epoll_wait` で眠るプロセスの待ち行列） |
| `struct epitem` | 252 | 監視する fd 1 つ。`rbn`（赤黒木の節）、`rdllink`（`rdllist` に入るときの鎖）、`ffd`（どのファイルか）、`pwqlist`（相手の待ち行列に入れた登録）、`event`（待つ種類） |
| `struct eppoll_entry` | — | 相手のファイル（パイプなど）の待ち行列に入れる登録。起こされたときの関数が `ep_poll_callback` |

```
  epoll のインスタンス（struct eventpoll）
  ┌────────────────────────────────────────────────────────────┐
  │ rbr（赤黒木）: 監視する fd を、(ファイル, fd) の順に並べる    │
  │      [epitem fd 4（パイプの読み口）]                         │
  │ rdllist: 準備のできた epitem の一覧        → （空）          │
  │ wq: epoll_wait で眠るプロセス              → （空）          │
  └────────────────────────────────────────────────────────────┘
            │ epitem の pwqlist
            ▼
  パイプ（相手のファイル）の待ち行列
  ┌───────────────────────────────────────────┐
  │ [eppoll_entry: 起こされたら ep_poll_callback] │
  └───────────────────────────────────────────┘
```

**2 つの向きの待ち行列**: epoll には待ち行列が 2 種類あります。

- 相手（パイプ）の待ち行列に、epoll の登録が入る（「パイプが読めるようになったら、epoll に知らせて」）
- epoll の `wq` に、`epoll_wait` するプロセスが入る（「epoll に準備のできた fd が来たら、私を起こして」）

## 2. 経路

**登録**（`epoll_ctl(epfd, EPOLL_CTL_ADD, fd 4, EPOLLIN)`）:

| 段 | 行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | 2750 | `SYSCALL_DEFINE4(epoll_ctl, ...)` | 利用者の `epoll_event` を写す |
| 2 | 2726 → 2639 | `do_epoll_ctl()` → `do_epoll_ctl_file()` | ADD なら 2695 行 `ep_insert` |
| 3 | 1896 | `ep_insert()` | epitem を作り、1915 行 `ep_register_epitem`（1884 行で赤黒木に入れる） |
| 4 | 1935・1944 | 〃 | `init_poll_funcptr(&epq.pt, ep_ptable_queue_proc)` を用意して、`ep_item_poll` で相手のファイルの poll を呼ぶ |
| 5 | （パイプ側） | `pipe_poll()` → `poll_wait()` | パイプは、自分の待ち行列を渡して、用意された関数を呼ぶ |
| 6 | 1609 | `ep_ptable_queue_proc()` | `eppoll_entry` を作り、起こされたときの関数を `ep_poll_callback` にして、パイプの待ち行列に入れる（1627〜1631 行） |
| 7 | 1958 | 〃 | 登録の時点でもう準備ができていれば、すぐ `rdllist` に足す |

**待つ**（`epoll_wait(epfd, …, 2000)`）:

| 段 | 行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | 2832 → 2807 | `SYSCALL_DEFINE4(epoll_wait)` → `do_epoll_wait()` | |
| 2 | 2255 | `ep_poll()` | 2285 行 `ep_events_available`: `rdllist` が空でなければ、眠らずに 2128 行 `ep_send_events` |
| 3 | 2330 | 〃 | 状態を `TASK_INTERRUPTIBLE` にする |
| 4 | 2339〜2341 | 〃 | 錠（`ep->lock`）の中で、もう一度確かめ、まだ無ければ `wq` に入る（`__add_wait_queue_exclusive`） |
| 5 | 2349 | 〃 | `schedule_hrtimeout_range`: 上限の時刻まで眠る（CPU を別のタスクに渡す） |

**起こす**（別のプロセスが `write(パイプの書き口)`）:

| 段 | 行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | （パイプ側） | `pipe_write()` → `__wake_up_common()` | パイプの待ち行列の登録を順に呼ぶ |
| 2 | 1491 | `ep_poll_callback()` | **書いたプロセスの文脈で動く**。1536 行で epitem を `rdllist` の末尾に足す |
| 3 | 1564 | 〃 | `wake_up(&ep->wq)`: 眠っている `epoll_wait` を起こす |
| 4 | 2128 | `ep_send_events()` | 起きた側が、`rdllist` から取り出して、利用者の配列に写す |

## 3. 簡略化した流れ

```
ep_poll(ep, 配列, 上限):                                   // 2255
    if rdllist が空でない: return ep_send_events(...)      // 2285
    繰り返す:
        自分の状態 = 眠る（シグナルで起きる）               // 2330
        錠を取る
        if rdllist が空: ep->wq に自分を入れる             // 2339〜2341
        錠を外す
        if 入れた: 上限まで眠る                            // 2349
        自分の状態 = 動く
        n = ep_send_events(...)                             // 起きたら集める
        if n > 0 or 時間切れ: return n

ep_poll_callback(パイプの待ち行列の登録):                  // 1491（書いた側の文脈）
    epi = 登録から epitem を得る
    if epi が rdllist にまだ無い: rdllist の末尾に足す     // 1536
    if ep->wq に眠る人がいる: 起こす                       // 1564
```

**「確かめてから眠る」までの取りこぼしを防ぐ**: 状態を先に「眠る」にしてから、錠の中で条件を確かめます。確かめた後、眠る前に `ep_poll_callback` が来ても、起こす処理が状態を「動く」に戻すので、`schedule` はすぐ戻ります。2330 行の上のコメントは、`ep_poll_callback` 側も同じ錠の中で `waitqueue_active()` を見るので、明示の障壁（barrier）が要らないと説明しています。

## 4. 計算量

| 操作 | 計算量 | 理由 |
|---|---|---|
| `epoll_ctl` ADD・DEL | 監視する fd の数 n に対して O(log n) | 赤黒木 |
| fd が準備できた | O(1) | `ep_poll_callback` が一覧の末尾に足すだけ |
| `epoll_wait` | 準備のできた fd の数 k に比例 | `rdllist` だけを見る。監視する fd の全部は見ない |

`select`・`poll` は、呼ぶたびに全部の fd を調べ、全部の待ち行列に登録し直します（n に比例）。epoll は、登録を 1 回にし、準備のできたものだけを一覧に集めます。p26 の「多数の接続のうち、少数だけが動く」サーバーで差が出ます。

## 5. 観測

`run_observe.sh` の 2 節（7.0.14-linuxkit）。`epoll_demo` の親（PID 32432）がパイプを監視し、子（32433）が 200 ms 後に書く【観測】:

```
epoll_demo-32432 tracing_mark_write: epoll: ctl add
epoll_demo-32432 ep_ptable_queue_proc <-pipe_poll                   ← 登録の段 5・6
epoll_demo-32432 tracing_mark_write: epoll: wait start
epoll_demo-32432 do_epoll_wait <-do_epoll_pwait.part.0
epoll_demo-32432 schedule_hrtimeout_range <-do_epoll_wait           ← 眠る（ep_poll は埋め込まれて見えない）
epoll_demo-32433 tracing_mark_write: epoll: child write
epoll_demo-32433 ep_poll_callback <-__wake_up_common                ← 子（書いた側）の文脈で動く
epoll_demo-32432 ep_send_events <-do_epoll_wait                     ← 親が起きて集める
epoll_demo-32432 tracing_mark_write: epoll: wait done
epoll_demo-32432 ep_poll_callback <-__wake_up_common                ← 親が終わるときに書き口を閉じた
```

- `ep_poll` は記録できず、`schedule_hrtimeout_range` の呼び出し元が `do_epoll_wait` と見えました。【推測】`ep_poll` は `static` で、`do_epoll_wait` に埋め込まれた（inline）ためです。
- 最後の `ep_poll_callback` は、親（32432）の文脈です。【推測】子が終わっても、親がまだ書き口を持っているので、パイプは閉じません。親が終わって書き口を閉じたときに、パイプが待ち行列を起こしました。

## 6. なぜこの形か・トレードオフ

- **呼び戻し（callback）で一覧に集める**: 準備のできたことを、起きた側（書いたプロセスや、割り込みの処理）が知らせます。待つ側は、一覧を見るだけです。
- **代わりに複雑になる**: `ep_poll_callback` は、割り込みの文脈で呼ばれることもあるので、眠れません。そのため、`rdllist` は spinlock（`ep->lock`）で守り、`ep_send_events` の間に来た知らせは別の一覧（`ovflist`）にためます【観測（構造体のコメント）】。
- **EPOLLEXCLUSIVE**: 多くのプロセスが同じ fd を待つと、1 回の書き込みで全員が起きます（thundering herd）。`ep_ptable_queue_proc` は、この印があると `add_wait_queue_exclusive` で入れ、起こすのを 1 つにします（1627〜1631 行）。

## 7. xv6 との対応

| xv6 | Linux v7.3 |
|---|---|
| `pipe.c:112` `piperead`: 空なら `sleep(&pi->nread)` | パイプの待ち行列に、プロセスか epoll の登録が入る |
| `proc.c:576` `wakeup(chan)`: 全プロセスを順に見て、同じ chan で眠る人を起こす | `__wake_up_common`: その待ち行列に入った登録だけを順に呼ぶ。登録ごとに関数（`ep_poll_callback` など）を持てる |
| `proc.c:547` `sleep_prepare` → 562 `sleep`（2 段） | `ep_poll` の 2330〜2349 行（状態 → 確かめ → 入る → 眠る） |
| 多くの fd を待つ仕組みは無い | epoll |

## 参考

- Linux v7.3: `fs/eventpoll.c`
- man `epoll(7)`、`epoll_ctl(2)`、`epoll_wait(2)`
- p26 の資料（epoll を使うイベントループ）
