# Go のランタイム: スケジューラ・システムコール・割り込み・netpoller（r03）

Go 1.27.5（linux/arm64）のランタイムを読みます。行番号は、すべて `src/runtime/` のこの版のものです。GC と map は `gc_map.md`。

## 読む順番

```
  0 docs/go_runtime.md（この資料）
  1 docs/gc_map.md
  2 examples/observe/main.go と run_observe.sh（観測）
  前提: p27（goroutine・チャネル。chansend・gopark を読んだ）、r01（clone・epoll・スケジューラ）、p26（イベントループ）
```

## 1. 目的と全体の形

Go のランタイムは、たくさんの goroutine を、少ない OS のスレッドの上で動かします。3 つの物で表します【公式（runtime2.go のコメント）を簡略化】:

| 物 | 構造体 | 何か | 数 |
|---|---|---|---|
| **G** | `g` | goroutine。自分のスタックと、止まった所のレジスタ（`g.sched`）を持つ | いくつでも（観測では 201） |
| **M** | `m` | OS のスレッド。G を動かす | 必要に応じて増える（観測では 5 → 204） |
| **P** | `p` | 「Go のコードを動かす権利」と、そのための資源（自分の G の待ち行列 `runq`、メモリの割り当ての cache など） | `GOMAXPROCS` 個（既定は CPU の数） |

```
  全体の待ち行列 sched.runq: [G] [G] …
        │（61 回に 1 回、または自分の runq が空のときに見る）
  P0 ── runnext: G7   runq: [G3][G4] …    ← M1（スレッド）が P0 を持って G を動かす
  P1 ── runnext: —    runq: []            ← M2 が P1 を持つ。空なら、P0 から半分盗む
  （システムコールで眠る M3 は、P を持たない。P は別の M に渡される）
  netpoller（epoll）: ネットワークの fd を待つ G は、ここに登録されて眠る（M も P も使わない）
```

**言語の境界**: ほとんどが Go（ランタイムだけが使える特別な書き方を含む）。スタックの切り替え（`gogo`）、システムコールの入口、割り込みの入口（`asyncPreempt`）は、アセンブリ（`asm_arm64.s`・`sys_linux_arm64.s`・`preempt_arm64.s`）。

## 2. `go f()` から、別のスレッドで f が動くまで（完了の条件）

| 段 | ファイル:行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | （コンパイラ） | `go f()` | `newproc(fn)` の呼び出しに変わる |
| 2 | `proc.go:5334` | `newproc` | システムのスタックに移って、5338 行 `newproc1`、5341 行 `runqput(pp, newg, true)`、5344 行 `wakep()` |
| 3 | `proc.go:5352` | `newproc1` | 5359 行 `gfget(pp)`（終わった G を使い回す）、無ければ 5361 行 `malg(stackMin)`（小さなスタックで新しく作る）。5389 行: 戻り先を `goexit` に、5391 行 `gostartcallfn`: 最初に動く所を f に。5424 行: 状態を `_Grunnable` に |
| 4 | `proc.go:7529` | `runqput(pp, gp, next=true)` | 新しい G を、今の P の **`runnext`**（次に動かす 1 つ）に入れる。前の `runnext` は `runq` の末尾へ。`runq` がいっぱいなら、半分を全体の待ち行列へ |
| 5 | `proc.go:3227` | `wakep` | 空いている P があり、仕事を探して回っている M（spinning）がいなければ、3258 行 `startm(pp, true, false)` |
| 6 | `proc.go:3050` | `startm` | 眠っている M があれば（`mget`）、3136 行 `notewakeup(&nmp.park)` で起こす（futex）。無ければ `newm` |
| 7 | `proc.go:2875` → 2924 | `newm` → `newm1` | 2942 行 `newosproc(mp)` |
| 8 | `os_linux.go:170` | `newosproc` | 184 行 `clone(cloneFlags, …)`。156 行 `cloneFlags = _CLONE_VM | _CLONE_FS | _CLONE_FILES | _CLONE_SIGHAND | _CLONE_SYSVSEM | _CLONE_THREAD`（= 0x50f00） |
| 9 | `proc.go:1864` → 1917 | `mstart` → `mstart1` | 新しいスレッドの入口。`schedule()` へ |
| 10 | `proc.go:4150` | `schedule` | `findRunnable()`（3404 行）で G を探す。自分の P の runq が空なら、ほかの P から盗む（`stealWork`、3843 行 → `runqsteal`、7781 行） |
| 11 | `proc.go:3346` | `execute` | 状態を `_Grunning` に、3397 行 `gogo(&gp.sched)`: G のスタックとレジスタに切り替え、f の先頭から動く |

**まとめ**（`go f()` を呼んだ M1 が、P0 で動き続けているとき）:

```
  M1（P0）: go f()
     → newproc1: G を作る（_Grunnable）
     → runqput: P0 の runnext に G
     → wakep: P1 が空いている → startm
          → 眠っている M2 があれば futex で起こす。無ければ clone(0x50f00) で M2 を作る
  M2: P1 を持って schedule → findRunnable → P1 の runq は空 → stealWork で P0 の runq から盗む
     → execute → gogo → f が M2（別のスレッド）で動く
  （M1 が先に f を動かすこともある: M1 が次に schedule したとき、P0 の runnext の G が最初に選ばれる）
```

【観測（r02 の記録）】containerd-shim（Go）のスレッドを作る clone の flags は 0x50f00 で、8 段の `cloneFlags` と一致しました。runc（cgo を使う）は 0x3d0f00 で、これに `SETTLS | PARENT_SETTID | CHILD_CLEARTID` が足されています。【推測】cgo を使うと、ランタイムはスレッドを glibc の `pthread_create` で作るためです。

## 3. `findRunnable` の探す順

`proc.go:3404` `findRunnable`:

| 順 | 行 | 何を見るか | 理由 |
|---|---|---|---|
| 1 | 3434 | トレースの読み手 | |
| 2 | 3447〜3448 | GC の印付けの仕事（GC 中なら） | GC の CPU の目標（25%、`mgcpacer.go:39`）を守る |
| 3 | 3458 | `schedtick % 61 == 0` なら、全体の待ち行列から 1 つ | コメント:「2 つの goroutine が、互いを起こし合って自分の runq を占めると、全体の待ち行列が飢える」 |
| 4 | 3484 | 自分の P の `runq`（`runqget`。`runnext` が先） | 錠なし。いちばん安い |
| 5 | 3491 | 全体の待ち行列から、まとめて取る | |
| 6 | 3511 | `netpoll(0)`（待たずに、準備のできたネットワークの G を取る） | コメント:「盗む前の最適化」 |
| 7 | 3532〜3537 | ほかの P から盗む（`stealWork`）。spinning の M は、忙しい P の数の半分まで | コメント:「GOMAXPROCS が大きく、並列にする仕事が少ないときに、CPU を食い過ぎないため」 |
| 8 | 3559 | 暇なときの GC の印付け | |
| 9 | 3769 | 何も無ければ、`netpoll(delay)` で epoll に眠るか、`stopm`（futex で眠る） | |

**盗む**: `runqsteal`（7781 行）は、相手の `runq` の**半分**を自分の `runq` に移します。自分の P の `runq` は、持ち主の M だけが末尾に足し、盗む側は先頭から取る、錠なしのリングバッファです（`runqput` の 7559 行 `atomic.LoadAcq(&pp.runqhead)`）。

## 4. システムコールと、P の受け渡し

- `entersyscall`（4776 行）: G がブロックしうるシステムコールに入る前に呼ばれる。M は P を持ったまま入る。
- `sysmon`（6537 行）: P を持たずに動く、特別な M。定期的に `retake`（6681 行）を呼ぶ。
- `retake`: 同じ `syscalltick` のまま 1 回の sysmon の周期（20 μs 以上）を過ぎたシステムコールの中の M から、P を取り上げて（`handoffp`、3146 行）、別の M に渡す。
- 【観測（ソース）】Go 1.27 には、P の状態の `_Psyscall` がありません（runtime2.go の P の状態は `_Pidle`・`_Prunning`・`_Pgcstop`・`_Pdead`）。システムコールの中の P も `_Prunning` のままで、`retake` は `setBlockOnExitSyscall` で見分けます。古い版の解説の「`_Psyscall`」は、この版には当てはまりません。
- `exitsyscall`（4922 行）: 戻ったら、元の P を取り返すか、空いている P を探す。無ければ、G を全体の待ち行列に入れて、M は眠る。

**観測 1**（`run_observe.sh` の 1 節、GOMAXPROCS=2）【観測】:

| 状態 | OS のスレッド | goroutine |
|---|---|---|
| 開始 | 5 | 1 |
| 200 の goroutine が TCP の read で待つ（netpoller） | 5 | 201 |
| 200 の goroutine が `nanosleep` のシステムコールで待つ | 204 | 201 |
| 全部が終わった後 | 204 | 1 |

- netpoller の待ちでは、goroutine だけが眠り、M は使いません（6 節）。
- システムコールの待ちでは、M ごとカーネルで眠ります。`retake` が P を取り上げて別の M に渡すので、眠る M の数だけスレッドが増えました。
- 終わった後もスレッドは残りました。【推測】眠る M として取っておき、次に使い回すためです。
- schedtrace（`run_observe.sh` の 3 節）でも、システムコールの待ちを始めた時点で `threads` が 7 から 204 に増えました。

## 5. 割り込み（preemption）

1 つの G が P を独り占めしないように、2 つの方法で止めます。

| 方法 | どこで止まるか | 仕組み |
|---|---|---|
| 協調的 | 関数の入口（スタックの確かめ）など | `g.preempt` と、スタックの上限を偽の値にして、入口の確かめで止まらせる |
| 非同期 | どこでも（安全な所なら） | シグナルを送り、シグナルの処理の中で、止まる関数の呼び出しを差し込む |

**非同期の割り込みの経路**:

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| 1 | `proc.go:6679` | `forcePreemptNS = 10 * 1000 * 1000`（10 ms）: 1 つの G に与える時間 |
| 2 | `proc.go:6681` `retake` | 6715〜6716 行: 同じ `schedtick` のまま 10 ms を過ぎた P に `preemptone` |
| 3 | `proc.go:6917` `preemptone` | G に印を付け、非同期の割り込みが使えれば `preemptM` |
| 4 | `signal_unix.go:369` `preemptM` | 386 行 `signalM(mp, sigPreempt)`: そのスレッドにシグナル。74 行 `sigPreempt = _SIGURG` |
| 5 | `signal_unix.go:342` `doSigPreempt` | 安全な所なら、348 行 `ctxt.pushCall(abi.FuncPCABI0(asyncPreempt), newpc)`: シグナルから戻った先で `asyncPreempt` が呼ばれるように、レジスタを書き換える |
| 6 | `preempt.go:317` `asyncPreempt2` | G を止めて、スケジューラに戻る |

**なぜ SIGURG か**（`signal_unix.go` の 70〜74 行の上のコメントの要約）: デバッガが既定で通す、ほかで使われにくい、などの条件で選んだ。アプリが受け取っても困らないように、偽の SIGURG に備えておく必要がある、と書いています【公式（コメント）】。

**観測 2**（`run_observe.sh` の 2 節。P を 1 つにして、足し算だけで回り続ける G の横で、main が 1 ms 眠る）【観測】:

| 条件 | main が起きるまで（3 回） | 回る G が動いた時間 |
|---|---|---|
| 既定（非同期の割り込みあり） | 11 ms・11 ms・11 ms | 約 2.9〜3.0 秒 |
| `GODEBUG=asyncpreemptoff=1` | 2.97 秒・3.04 秒・2.91 秒 | 同じ（回る G が終わるまで main は動けない） |

- 11 ms は、`forcePreemptNS`（10 ms）と、sysmon の確かめの間隔の分と合います。
- **途中の誤り**: 最初は、ループの条件に `time.Now()` を使いました。`time.Now` は Go の関数なので、その入口の協調的な割り込みで止まれてしまい、`asyncpreemptoff=1` でも main がすぐ動けました。関数を一切呼ばないループに直して、差が出ました。協調的な割り込みは「関数を呼ぶ所」でしか効かないことの、実際の例です。

## 6. netpoller

ネットワークの fd の待ちを、epoll にまとめます（p26 のイベントループを、ランタイムが代わりに持っている形）。

| 段 | ファイル:行 | 何をするか |
|---|---|---|
| 1 | `netpoll_epoll.go:36` `netpollinit` | 38 行 `epoll_create`。起こすための eventfd も登録（`netpollBreak`、81 行） |
| 2 | `netpoll_epoll.go:64` `netpollopen` | fd を作ったときに 1 回だけ `epoll_ctl(ADD)`。66 行 `EPOLLIN | EPOLLOUT | EPOLLRDHUP | EPOLLET`（**エッジトリガー**） |
| 3 | `netpoll.go:342` `poll_runtime_pollWait` → 548 行 `netpollblock` | read が `EAGAIN` なら、575 行 `gopark(netpollblockcommit, …)`: G だけを眠らせる |
| 4 | `netpoll_epoll.go:113` `netpoll(delay)` | 133 行 `epoll_wait`。準備のできた fd の G を `netpollready`（`netpoll.go:494`）で集めて返す |
| 5 | 呼ぶ所 | `findRunnable` の 3511 行（待たない）・3769 行（仕事が無いとき、待つ）、`sysmon` の 6622 行（10 ms 以上 netpoll されていなければ） |

- **エッジトリガーで、登録は 1 回**: 毎回の待ちで `epoll_ctl` を呼ばずに済みます。エッジトリガーなので、read は `EAGAIN` まで読み切る前提です（標準ライブラリの `internal/poll` がそう書かれている【推測（未読）】）。
- r01 の `epoll.md` の、カーネル側の `ep_poll` と `ep_poll_callback` が、この下で動いています。

## 7. 状態の図

**G の状態**（`runtime2.go:37〜99`）:

```
               newproc1                    execute
  _Gidle ──malg──> _Gdead ──────────────> _Grunnable ─────────> _Grunning
                     ▲   （gfget で使い回す）   ▲   ▲                 │ │ │ │
                     │                         │   │  gopark        │ │ │ └─ goexit0 ──> _Gdead
                     │                         │   └─ ready ── _Gwaiting <──┘ │ │
                     │                         │      （チャネル・netpoll・ │ │
                     │                         │        タイマー・錠）       │ │
                     │                         │                           │ │
                     │                         └── exitsyscall ── _Gsyscall <┘ │ entersyscall
                     │                         │                              │
                     │                         └── 再開 ── _Gpreempted <────────┘ 非同期の割り込み
                     │                                                         （協調的な割り込みは _Grunnable へ直接）
  _Gcopystack: スタックを広げる・縮める間（_Grunning・_Gwaiting から一時的に）
```

**P の状態**（`runtime2.go:132〜162`、Go 1.27）:

```
  _Pidle ──acquirep（M が持つ）──> _Prunning ──releasep──> _Pidle
                                     │  （システムコールの中も _Prunning のまま。retake で取り上げられる）
                                     └──── STW（GC など）──> _Pgcstop ──> _Pidle / _Prunning
  _Pdead: GOMAXPROCS を減らしたとき
```

**M の状態**（状態の定数は無い。何をしているかで表す）:

```
  clone（newosproc）→ mstart → schedule ─┬─ G を動かす（P を持つ）
                                         ├─ spinning（P を持ち、仕事を探して回る）
                                         ├─ システムコールの中（P を取り上げられることがある）
                                         └─ stopm → mPark（futex で眠る。startm の notewakeup で起きる）
```

## 8. なぜこの形か・トレードオフ

- **P を挟む**: M（スレッド）は、システムコールでいくらでも増えうる。P の数（GOMAXPROCS）で「同時に Go のコードを動かす数」を決め、P ごとの待ち行列とメモリの cache で、錠を減らします。
- **盗む**: 仕事の偏りを、暇な P が自分で直します。全体の錠を取らずに済みます。代わりに、spinning の M が CPU を使います（3532 行の上限）。
- **netpoller**: 1 万の接続を待っても、スレッドは増えません（観測 1）。代わりに、ランタイムの中に epoll の仕組みを持ち、fd を非ブロックにする必要があります。
- **非同期の割り込み**: 関数を呼ばないループでも止められます（観測 2）。代わりに、どこで止まってもよいように、コンパイラが安全な所の情報を出し、ランタイムがレジスタを全部保存する必要があります。

## 確かめていないこと

- 協調的な割り込みの「スタックの上限を偽の値にする」の行（`stackPreempt`）。
- `internal/poll` の、エッジトリガーを前提にした read の書き方。
- 終わったスレッドを残す理由と、上限（`debug.SetMaxThreads` の既定 10000）。
- cgo を使うと `pthread_create` でスレッドを作ること（r02 の flags の違いの理由の推測）。

## 参考

- Go 1.27.5: `src/runtime/proc.go`、`runtime2.go`、`os_linux.go`、`signal_unix.go`、`preempt.go`、`netpoll.go`、`netpoll_epoll.go`
- p27 の資料（チャネルと gopark）、r01 の `epoll.md`・`sched.md`
