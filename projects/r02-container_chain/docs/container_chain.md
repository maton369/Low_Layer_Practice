# コンテナの実行の連鎖（r02）

`docker run --rm IMAGE true` から、コンテナの中で `true` が動き出すまでを、部品ごとに辿ります。

- 版: Docker Engine 29.9.2、containerd v2.4.2、runc 1.5.2（Docker Desktop で動いているものと同じ）。行番号は、この版のものです。
- 観測: Docker Desktop の Linux VM（7.0.14-linuxkit、arm64）の ftrace のイベント。

## 読む順番

```
  0 docs/container_chain.md（この資料。全体）
  1 docs/runc_init.md（runc の中の詳しい流れ）
  2 examples/run_observe.sh と、その出力（観測）
  前提: p11（コンテナランタイムの自作）、p23（PID 1・ゾンビ・subreaper）、r01（clone・fork）
```

## 1. 目的と全体の形

コンテナは、「namespace（見えるものを分ける）・cgroup（使える量を制限する）・root ファイルシステムの付け替え・seccomp などの制限」を組み合わせた、ふつうのプロセスです。Docker は、それを作る仕事を 4 つの部品に分けています。

```
  docker（CLI、ホストの Mac）
     │ HTTP（REST）  POST /containers/create、POST /containers/{id}/start
     ▼
  dockerd（VM の中）           イメージ・ネットワーク・ボリュームを管理し、OCI の spec（config.json）を作る
     │ gRPC  Containers.Create、Tasks.Create、Tasks.Start
     ▼
  containerd                  コンテナとタスクの台帳。shim を起動する
     │ fork/exec「containerd-shim-runc-v2 … start」→ shim が自分を別に起動し直し、ソケットの場所を返す
     │ ttrpc（軽い RPC）  Task.Create、Task.Start
     ▼
  containerd-shim-runc-v2     コンテナ 1 つにつき 1 つ（共有することもある）。コンテナの親として残り、終了を見届ける
     │ fork/exec「runc create」「runc start」「runc delete」
     ▼
  runc                        OCI の spec を読み、namespace・cgroup・rootfs・seccomp を作って、コマンドを exec する
     │ fork/exec「/proc/self/fd/N init」（自分の写し）
     ▼
  runc init → コンテナの PID 1（true）
```

| 部品 | 言語 | 役割の境界 |
|---|---|---|
| dockerd | Go | Docker の機能（イメージ・ネットワーク・ログ）。カーネルの機能は直接は使わない（ネットワークの namespace への `setns` を除く） |
| containerd | Go | コンテナの管理の土台（Kubernetes も使う）。実際にプロセスを作るのは shim と runc |
| shim | Go | containerd が再起動しても、コンテナが動き続けるための中継ぎ |
| runc | Go と C | OCI のランタイムの参照実装。namespace に入る部分（nsexec）は C で、Go のランタイムが始まる前に動く |

## 2. 段ごとの経路

**dockerd**（`moby/moby` docker-v29.9.2）:

| ファイル:行 | 関数 | 何をするか |
|---|---|---|
| `daemon/server/router/container/container_routes.go:283` | `postContainersStart` | 303 行で `ContainerStart` |
| `daemon/start.go:49` → 82 | `ContainerStart` → `containerStart` | 167 行 `createSpec`（OCI の spec を作る）、198 行で使う shim を決める |
| `daemon/oci_linux.go:1025` | `createSpec` | 1040 行 `WithNamespaces`、1042 行 `WithSeccomp`、1033 行 `WithResources`（cgroup の上限）。279〜280 行: カーネルが対応していれば時間の namespace も残す |
| `daemon/start.go:203` | `libcontainerd.ReplaceContainer` | → `daemon/internal/libcontainerd/remote/client.go:119` `NewContainer`（130 行で containerd に Containers.Create） |
| `daemon/start.go:233` | `ctr.NewTask` | → `client.go:149`・216 行 → containerd のクライアント `container.go:226`、297 行 `TaskService().Create`（gRPC） |
| `daemon/start.go:248` | `initializeCreatedTask` | タスクを作った後、始める前の準備【推測: 観測の dockerd の `setns`（ネットワークの namespace）は、この辺り】 |
| `daemon/start.go:252` | `tsk.Start` | → `client.go:240` → `task.go:249`、256 行 `TaskService().Start`（gRPC） |

**containerd**（v2.4.2）:

| ファイル:行 | 関数 | 何をするか |
|---|---|---|
| `plugins/services/tasks/local.go:171` | `(*local).Create` | 277 行 `rtime.Create` |
| `core/runtime/v2/task_manager.go:159` | `(*TaskManager).Create` | 192 行 `m.manager.Start`（shim を起動）、226 行 `shimTask.Create` |
| `core/runtime/v2/shim_manager.go:205` → 348 | `Start` → `startShim` | 365 行 `shimBinary`、372 行 `b.Start` |
| `core/runtime/v2/binary.go:66` | `(*binary).Start` | 78 行 `Action: "start"` で shim を起動し、115 行 `cmd.CombinedOutput()` で、shim が書いたソケットの場所を受け取る。134 行 `makeConnection`（ttrpc） |
| `core/runtime/v2/shim.go:713`・807 | `(*shimTask).Create`・`Start` | 737 行・808 行で shim に ttrpc |

**shim**（`containerd-shim-runc-v2`）:

| ファイル:行 | 関数 | 何をするか |
|---|---|---|
| `cmd/containerd-shim-runc-v2/manager/manager_linux.go:187` | `(manager).Start` | 「start」で起動されたとき。155 行でソケットを作り、196 行 `newCommand`（89 行 `os.Executable()` = 自分自身）、253 行 `cmd.Start()` で、自分を本体として起動し直す。277 行で本体を cgroup に入れる |
| `pkg/shim/shim.go:206` | `run` | 本体として動くとき。232〜233 行 `subreaper()`（`shim_linux.go:30` `reaper.SetSubreaper(1)`）: 孤児になった子孫を、自分が引き取る |
| `cmd/containerd-shim-runc-v2/task/service.go:222` | `(*service).Create` | 228 行 `runc.NewContainer` |
| `cmd/containerd-shim-runc-v2/runc/container.go:47` | `NewContainer` | 120 行 `mount.All`（イメージの層を rootfs にマウントする）、124 行 `newInit` |
| `cmd/containerd-shim-runc-v2/process/init.go:110` | `(*Init).Create` | 119 行（端末が要るときは、端末を受け取るソケットを作る）、149 行 `p.runtime.Create` |
| `vendor/github.com/containerd/go-runc/runc.go:203` | `(*Runc).Create` | 204 行 `"create", "--bundle", bundle` で `runc create` を起動 |
| `task/service.go:295` → `process/init.go:272` → `runc.go:247` | `Start` | 248 行 `runc start <id>` |

**runc**（1.5.2）の中は、`runc_init.md` に分けました。要点は次のとおりです。

| 段 | ファイル:行 | 呼ぶシステムコール（【観測】した主なもの） |
|---|---|---|
| `runc create` | `create.go:63` → `utils_linux.go:367` → `libcontainer/container_linux.go:309` | `mkfifo`（exec の fifo、458 行）、自分の写しを作って `clone`＋`execve("/proc/self/fd/6", "init")`、`mkdir`（cgroup）、cgroup への書き込み、`unshare(CLONE_FS)`＋`setns(CLONE_NEWNS)`（`process_linux.go:705`・718） |
| `runc init` の段 0・1・2（C） | `libcontainer/nsenter/nsexec.c:855`・1010・1169 | `prctl(PR_SET_NAME)`、`clone(CLONE_PARENT)` ×2、`unshare`（7 つの namespace） |
| `runc init`（Go） | `libcontainer/standard_init_linux.go:51` | `pivot_root(".", ".")`、`sethostname`、`seccomp`（フィルター）、exec の fifo に書いて待つ、`execve` |
| `runc start` | `start.go:39` → `container_linux.go:233` | exec の fifo を読む（これで `runc init` が exec に進む） |

## 3. プロセスの親子と fd の受け渡し

```
  containerd (280)
   └─ shim「start」(38754)  ──起動し直す──>  shim 本体 (38763)   ← subreaper。containerd とは ttrpc のソケットでつながる
        （ソケットの場所を stdout に書いて終わる）     │
                                                    ├─ runc create (38775)
                                                    │    │ 環境変数で fd の番号を渡す:
                                                    │    │   _LIBCONTAINER_INITPIPE  socketpair  設定（netlink の形）を送る
                                                    │    │   _LIBCONTAINER_SYNCPIPE  socketpair  段の同期（procReady など）
                                                    │    │   _LIBCONTAINER_LOGPIPE   pipe        runc init のログ
                                                    │    │   _LIBCONTAINER_FIFOFD    O_PATH      exec の fifo（状態のディレクトリの中）
                                                    │    ├─ runc init 段 0「runc:[0:PARENT]」(38784)   ← execve("/proc/self/fd/6")
                                                    │    ├─ 段 1「runc:[1:CHILD]」(38785)             ← CLONE_PARENT なので、親は runc create
                                                    │    └─ 段 2「runc:[2:INIT]」(38786)              ← 同じく。新しい namespace の中で PID 1
                                                    │         … exec の fifo に書き込んで、読まれるまで待つ
                                                    │  （runc create が終わる → 段 2 は孤児 → subreaper の shim の子になる）【推測】
                                                    ├─ runc start (38814)  ── exec の fifo を読む ──> 段 2 が execve("/usr/bin/true")
                                                    └─ runc delete【推測】(38821)
```

（PID は 1 回目の観測の値）

- **`CLONE_PARENT`**: 新しいプロセスの親を、呼んだプロセスの親にします（man `clone(2)`）。【観測】段 0 と段 1 の `clone` の flags は 0x8011（`CLONE_PARENT` 0x8000 ＋ `SIGCHLD` 0x11）でした。
- **subreaper**: 親が先に終わった子孫は、ふつう PID 1 の子になります。`PR_SET_CHILD_SUBREAPER` を付けたプロセスがいれば、その子になります（man `prctl(2)`）。shim は、これでコンテナの PID 1 の終了を見届けます。

## 4. 観測

`examples/run_observe.sh` の 2 回目の結果（shim の起動を 0 ms とした時刻）【観測】:

| 時刻 | プロセス | イベント |
|---|---|---|
| 0.0 ms | containerd の子 | `execve` containerd-shim-runc-v2（「start」） |
| 4.5 | shim の子 | `execve` containerd-shim-runc-v2（本体として起動し直す） |
| 11.4 | shim のスレッドの子 | `execve` /usr/bin/runc（`runc create`） |
| 19.7 | runc の子 | `execve` /proc/self/fd/6（runc の写しを `runc init` として） |
| 20.8 | runc create | `cgroup_mkdir` /docker/<コンテナ id> |
| 28.0 | runc create | `cgroup_attach_task`（runc init を cgroup に入れる） |
| 28.3 | runc init | 名前を `runc:[0:PARENT]` に。`clone(0x8011)` |
| 28.6 | `runc:[1:CHILD]` | `unshare(0x6e020080)` = NET・PID・IPC・UTS・CGROUP・NS・TIME |
| 31.3 | `runc:[2:INIT]` | 段 1 が `clone(0x8011)` で作った |
| 33.8 | runc create のスレッド | `unshare(0x200 = CLONE_FS)`、`setns(…, 0x20000 = CLONE_NEWNS)` |
| 44.2 | `runc:[2:INIT]` | `pivot_root(".", ".")` |
| 44.6 | 〃 | `sethostname("r02-observed")` |
| 55.5 | 〃 | `seccomp(SET_MODE_FILTER, flags 4 = SPEC_ALLOW)` |
| 68.5 | runc create | 終わる |
| 70.9〜82.6 | dockerd | `setns(…, 0x40000000 = CLONE_NEWNET)` ×10 |
| 95.6 | shim のスレッドの子 | `execve` /usr/bin/runc（`runc start`【推測: 引数は記録していない】） |
| 109.4 | `runc:[2:INIT]` | `execve` /usr/bin/true |
| 111.1 | true | 終わる |
| 130.6 | shim のスレッドの子 | `execve` /usr/bin/runc（`runc delete`【推測】） |

- 1 回目の観測も、同じ順でした（PID と時刻だけが違う）。
- **混ざったコンテナ**: 1 回目の記録には、同じ時間に別のコンテナ（`/cockroach/cockroach` を動かすもの）の起動も入っていました。【推測】手元で再起動を繰り返しているコンテナです。`summarize.sh` は、containerd が起動した shim の子孫だけを選んで、これを除きます。
- **seccomp の呼び出し**: runc の各プロセスは、引数の無い `seccomp` を 9 回ずつ呼びました。【推測】libseccomp が、カーネルの対応する機能を確かめる呼び出しです。本物のフィルターは、`runc:[2:INIT]` の 1 回（55.5 ms）だけです。
- **Go の `os/exec`**: shim と runc は、子を作るとき、`clone(0x5100)` ですぐ終わる子を 1 つ作ってから、`clone(0x5111)` で本当の子を作りました。【推測】0x5111 は `CLONE_VM | CLONE_VFORK | CLONE_PIDFD | SIGCHLD` で、Go の `os/exec` の起動の仕方です。0x5100 は、pidfd が使えるかの確かめと思われます（Go のソースは読んでいない）。

## 5. p11 の自作との差

| 項目 | p11（`projects/p11-container`） | runc 1.5.2 | 差の理由 |
|---|---|---|---|
| namespace を作る | Go の `exec.Cmd` の `Cloneflags` で、1 回の `clone`（PID・NS・UTS・IPC）（`run.go:80`） | C の nsexec が、Go のランタイムの前に、`unshare` と `clone(CLONE_PARENT)` を 2 回 | user namespace を先に作る必要、`setns` は多スレッドのプロセスでは制限がある（Go のランタイムはすぐスレッドを増やす）【簡略化】 |
| namespace の種類 | 4 つ | 7 つ（NET・CGROUP・TIME を足す。user は設定による） | |
| 自分を init として起動 | `/proc/self/exe init …`（`run.go:69`） | `/proc/self/fd/N init`（自分の写し。`container_linux.go:502〜530`） | 写しを使うのは、コンテナの中から runc の実行ファイルを書き換えられないようにするため（コメント）【未確認: 過去の CVE との関係は調べていない】 |
| 設定の渡し方 | コマンドの引数 | socketpair で netlink の形のデータ（`bootstrapData`、1043 行）と JSON | 長い設定、段の間の同期 |
| create と start | 1 つ（すぐ exec） | 分かれている（exec の fifo で待つ） | 準備（ネットワークなど）を、コマンドが動く前に済ませるため |
| rootfs | `pivot_root(rootfs, .oldroot)` して `/.oldroot` を外す（`init.go:77`・91） | `pivot_root(".", ".")` して、古い root を `MNT_DETACH` で外す（`rootfs_linux.go:1164`） | 置き場所のディレクトリを作らずに済む（コメント: LXC の方法） |
| cgroup | `clone` の時点で cgroup に入れる（`run.go:82` のコメント） | 親が、子を作った後、設定を送る前に cgroup に入れる（`process_linux.go:827` → 849） | どちらも、コマンドが動く前に上限がかかる |
| seccomp・AppArmor・権限を下げる | なし | あり | |
| 親が先に終わる | `ctr` が待つ | shim が subreaper として引き取る | containerd の再起動に耐えるため |

## 6. なぜこの形か・トレードオフ

- **部品を分ける**: dockerd や containerd を更新・再起動しても、コンテナを止めないためです。shim がコンテナの親として残り、containerd とはソケットで話します。代わりに、コンテナ 1 つあたり shim のプロセスが 1 つ増えます。
- **runc を毎回起動する**: runc は、常駐しません。`create`・`start`・`delete` のたびに起動して終わります。【観測】`runc create` は約 57 ms 動いていました（11.4 ms → 68.5 ms）。常駐しない分、状態はファイル（状態のディレクトリ）に置きます。
- **Go と C を混ぜる**: Go は書きやすいが、プロセスの始めから多スレッドです。namespace に入る処理は、単一スレッドの間に C で行い、その後に Go のランタイムを始めます（`init.go:10〜14` のコメント）。

## 確かめていないこと

- 観測の runc の 2 つ目・3 つ目が `runc start`・`runc delete` であること（引数を記録していない。時刻の順と、shim のコードから推測）。
- dockerd の `setns(CLONE_NEWNET)` ×10 が、どのコード（ネットワークの設定）から来たか。
- 段 2 が、`runc create` の終わりの後に shim の子になったこと（`sched_process_fork` からは親子の付け替えは見えない）。
- `/proc/self/fd/6` が、メモリの上の写し（memfd）か、ファイルの写しか（`exeseal` パッケージは読んでいない）。
