# runc の中: create → init → start（r02）

`runc create` が、namespace・cgroup・root ファイルシステム・seccomp を作り、`runc start` でコマンドが動き出すまでを辿ります。行番号は runc 1.5.2（`opencontainers/runc` v1.5.2）です。全体は `container_chain.md`。

## 1. 流れの全体

```
  runc create（親、Go）                                   runc init（子）
  ─────────────────────────────────────────────          ────────────────────────────────────────────────
  exec の fifo を作る（mkfifo、0622）
  自分の写し（/proc/self/fd/N）を "init" で起動 ───────>  [C] nsexec（Go のランタイムより前）
  子を cgroup に入れる                                     段 0 PARENT: 設定を待つ
  設定（netlink の形）を INITPIPE に書く ───────────────>  段 0: 設定を読む → clone(CLONE_PARENT) → 段 1
                                                          段 1 CHILD: unshare（7 つの namespace）
                                                                      → clone(CLONE_PARENT) → 段 2
                                                          段 2 INIT: Go のランタイムに戻る
                                                          [Go] Init: rootfs を用意 → pivot_root
                                                                     sethostname → seccomp
  SYNCPIPE で procReady を受け取る <──────────────────────        → 親に「準備できた」
  （フックを動かす）→ procRun を返す ─────────────────────>
  終わる                                                        exec の fifo を O_WRONLY で開く（読む人が来るまで止まる）

  runc start
  exec の fifo を O_RDONLY で開いて読む ─────────────────>  開けた → "0" を書く → execve(コマンド)
```

## 2. runc create（親）

| ファイル:行 | 関数 | 何をするか |
|---|---|---|
| `create.go:63` | `create` の Action | `startContainer(context, CT_ACT_CREATE, nil)` |
| `utils_linux.go:367` → 183 | `startContainer` → `createContainer` | spec から設定を作り、202 行 `libcontainer.Create`（状態のディレクトリを作る） |
| `utils_linux.go:222` | `(*runner).run` | 279 行 `r.container.Start(process)`（create なので、exec は待たせる） |
| `libcontainer/container_linux.go:205` → 309 | `Start` → `start` | 324 行 `createExecFifo`（458 行 `unix.Mkfifo(…, 0o622)`）、368 行 `parent.start()` |
| `container_linux.go:496` | `newParentProcess` | 507〜527 行: 自分の実行ファイルの写しを作る（`exeseal.CloneSelfExe`）。530 行 `exec.Command(exePath, "init")`。fd を `ExtraFiles` で渡し、番号を環境変数で知らせる（556 行 INITPIPE、560 行 SYNCPIPE、565 行 LOGPIPE、492 行 FIFOFD） |
| `container_linux.go:625` | `newInitProcess` | 633 行 `bootstrapData(c.config.Namespaces.CloneFlags(), …)`: nsexec に渡す設定（作る namespace の flags、uid の対応など）を、netlink のメッセージの形にする |
| `libcontainer/process_linux.go:779` | `(*initProcess).start` | 781 行 `p.cmd.Start()`（子を起動）、827 行 `p.manager.Apply(p.pid())`（子を cgroup に入れる）、849 行 `io.Copy(initSockParent, bootstrapData)`（設定を送る）、853 行 段 2 の PID を受け取る、868 行 段 0・1 の終わりを待つ |
| `process_linux.go:910` | 〃（同期の処理） | `parseSync`: 984 行 `procReady` → 1014 行 `procRun` を返す。1017 行 `procHooks` → 1019 行 `p.manager.Set`（cgroup の上限を書く）。941 行 `procSeccomp`（seccomp の通知を使う場合） |
| `process_linux.go:683` | `goCreateMountSources` | スレッドを固定し、705 行 `unshare(CLONE_FS)`、718 行 `setns(…, CLONE_NEWNS)` でコンテナのマウントの namespace に入る。そこでマウントの元を開いて、子に渡す |

**なぜ cgroup に入れてから設定を送るか**: 子（nsexec）は、設定を読むまで止まっています。その間に cgroup に入れるので、子が namespace を作り、コマンドを動かす前に、上限がかかります【観測（コードの順と、観測の `cgroup_attach_task` → 段 0 の名前の変更の順）】。

## 3. runc init の C の部分（nsexec）

`init.go:7` で `libcontainer/nsenter` を import します。この package は、C の関数 `nsexec()` を、Go の `main` より前に動くように登録します【簡略化】。`init.go:10〜14` のコメント:「`init` の引数で起動されたら、nsexec の後、main の前に `libcontainer.Init()` を呼ぶ」。

| ファイル:行 | 何をするか |
|---|---|
| `libcontainer/nsenter/nsexec.c:725` `nsexec()` | 743 行 `_LIBCONTAINER_INITPIPE` が無ければ、何もしないで Go に戻る（ふつうの runc の命令）。あれば 761 行 `nl_parse` で設定を読む |
| 855 行 `case STAGE_PARENT` | 862 行 名前を `runc:[0:PARENT]` に。867 行 `clone_parent(&env, STAGE_CHILD)` |
| 1010 行 `case STAGE_CHILD` | 1023 行 名前を `runc:[1:CHILD]` に。1033 行 既存の namespace に入る（`setns`、指定があれば）。1055 行 user namespace を作る（指定があれば）。1107 行 `try_unshare(config.cloneflags, "remaining namespaces")`。1132 行 `clone_parent(&env, STAGE_INIT)` |
| 1169 行 `case STAGE_INIT` | 1188 行 名前を `runc:[2:INIT]` に。1223 行 `return`: Go のランタイムに進む |
| 315 行 `clone_parent()` | `clone(CLONE_PARENT | SIGCHLD)` で、親を同じにした子を作る |

**なぜ 2 回 clone するか**（800〜844 行のコメントの要約【簡略化】）:

- **namespace の flags を `clone` に全部渡さない**: rootless のコンテナなど、namespace の作り方を細かく分けたい使い方があり、SELinux の都合で `clone(CLONE_NEWUSER)` もできないため、`unshare` で分けて作ります。
- **user namespace は「clone してから unshare」**: 先に `unshare(CLONE_NEWUSER)` すると、元の namespace での権限を失い、uid の対応を 2 つ以上にできないためです。段 0 の仕事は、段 1 の `/proc/<pid>/{setgroups,uid_map,gid_map}` を書くことだけです。
- **PID namespace は子から有効**: 「PID namespace は子にだけ効く」ので、`unshare` の後にもう一度 fork が要ります（段 1 → 段 2）。【仕様】man `pid_namespaces(7)` も同じ（`unshare(CLONE_NEWPID)` の後に作る子が、新しい namespace の最初のプロセスになる）。
- **古いカーネルの不具合**: 古いカーネル（コメントによると Linux 3.12 まで）では、`CLONE_PARENT` と `CLONE_NEWPID` を一緒に使えなかったので、`unshare` してから `clone` します。
- 【観測】段 1 の `unshare` の flags は 0x6e020080（NET・PID・IPC・UTS・CGROUP・NS・TIME）。user namespace は入っていません（Docker の既定では使わない）。

## 4. runc init の Go の部分

| ファイル:行 | 関数 | 何をするか |
|---|---|---|
| `libcontainer/init_linux.go:106` → 128 | `Init` → `startInitialization` | 190 行 `_LIBCONTAINER_FIFOFD` から exec の fifo を受け取る |
| `init_linux.go:241` | `containerInit` | 266 行 `linuxStandardInit.Init()` |
| `libcontainer/standard_init_linux.go:51` | `(*linuxStandardInit).Init` | 下の表 |

`linuxStandardInit.Init` の順:

| 行 | 何をするか |
|---|---|
| 91 | `prepareRootfs`（`rootfs_linux.go:170`）: マウント（`/proc`・`/dev` など）、デバイスを作る（101 行）、`/dev/ptmx`（104 行）。237 行 `pivotRoot(rootFd)` |
| `rootfs_linux.go:1146` | `pivotRoot`: 1164 行 `pivot_root(".", ".")`。古い root を `MS_SLAVE` にしてから `MNT_DETACH` で外す（コメント: 外す操作がホストに伝わらないように） |
| 122 | `sethostname` |
| 131 | AppArmor のプロファイル |
| 180 | `syncParentReady`: 親に procReady を送り、procRun を待つ |
| 191・239 | `seccomp.InitSeccomp`（NoNewPrivileges の有無で、入れる時点が違う） |
| 264 | exec の fifo を `O_WRONLY` で開き直す（**読む人が来るまで、ここで止まる**） |
| 269 | `"0"` を書く |
| 303 | `linux.Exec(name, args, env)`: コンテナのコマンドに置き換わる |

## 5. runc start

| ファイル:行 | 何をするか |
|---|---|
| `start.go:39` | `container.Exec()` |
| `container_linux.go:227` → 233 | `Exec` → `exec`: exec の fifo を `O_RDONLY` で開き（`fifoOpen`、270 行）、`readFromExecFifo`（256 行）で中身を読む |

**exec の fifo の仕組み**: 名前付きパイプ（FIFO）は、書く側を開くと、読む側が開くまで止まります（man `fifo(7)`）【仕様】。`runc init` は、これを「start の合図を待つ錠」に使っています。

- `runc create` が返った時点で、コンテナの PID 1 はもう存在し、namespace も rootfs もできています。コマンドだけが、まだ動いていません。
- その間に、dockerd がネットワークなどの準備をします。【観測】dockerd の `setns(CLONE_NEWNET)` は、`runc create` の終わり（68.5 ms）と `runc start`（95.6 ms）の間でした。

## 6. 図: runc init の fd

```
  runc create（親）                                      runc init（子）
  ┌──────────────────────────┐                          ┌──────────────────────────────────┐
  │ initSockParent ◀─────────┼──── socketpair ─────────▶│ fd 3: _LIBCONTAINER_INITPIPE=3 【例】│
  │ syncSockParent ◀─────────┼──── socketpair ─────────▶│ fd 4: _LIBCONTAINER_SYNCPIPE=4     │
  │ logPipe（読む）◀──────────┼──── pipe ───────────────│ fd 5: _LIBCONTAINER_LOGPIPE=5      │
  │                          │                          │ fd 6: _LIBCONTAINER_FIFOFD=6       │
  │                          │                          │       （exec の fifo、O_PATH）      │
  └──────────────────────────┘                          └──────────────────────────────────┘
                                                            ※ fd の番号は【例】。stdio の 3 つの後に、ExtraFiles の順に並ぶ
                                                            ※ /proc/self/fd/6 で起動した観測の「6」は、runc の写しの fd（別のもの）
```

## 7. なぜこの形か・トレードオフ

- **C を Go の前に動かす**: Go のランタイムは、始まるとすぐスレッドを増やします。`setns` で user・mount の namespace に入ることや、`unshare(CLONE_NEWUSER)` は、多スレッドのプロセスでは制限があります（man `setns(2)`・`unshare(2)`）。そのため、単一スレッドのうちに C で済ませます。代わりに、C と Go をまたぐコードになり、読みにくくなります。
- **自分の写しで init を起動する**: コンテナの中のプロセスが `/proc/<runc の PID>/exe` を通してホストの runc の実行ファイルを書き換える、という攻撃を防ぐためと考えられます（`container_linux.go:502〜506` のコメント「コンテナがファイルを上書きできても、ほかのコンテナに影響しないように」）【推測: 具体的な CVE は、この課題では確かめていない。v09 で扱う】。
- **create と start を分ける**: OCI のランタイムの仕様が、create と start を分けています【未確認: OCI runtime-spec の文書は、この環境では読んでいない】。準備と実行の間に、上の層（dockerd・Kubernetes）が介入できます。

## 参考

- runc 1.5.2: `create.go`、`start.go`、`init.go`、`utils_linux.go`、`libcontainer/container_linux.go`、`process_linux.go`、`init_linux.go`、`standard_init_linux.go`、`rootfs_linux.go`、`nsenter/nsexec.c`
- man `clone(2)`、`unshare(2)`、`setns(2)`、`pivot_root(2)`、`fifo(7)`、`prctl(2)`
- p11 の資料（`projects/p11-container/docs/container_basics.md`）
