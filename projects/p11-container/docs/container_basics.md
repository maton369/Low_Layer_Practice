# 小さなコンテナランタイムの入門（p11-container、02-9）

コンテナは、特別な仮想の機械ではありません。**ふつうのプロセスに、3 つの仕組みを組み合わせたもの** です。この課題では、Docker の中で動いている runc（コンテナを実際に起動する部品）の基本の部分を、Go の 4 ファイル（標準ライブラリだけ）で作りました。

```
  コンテナ = プロセス
           + namespace   （見え方を分ける: PID・マウント・ホスト名・IPC …）
           + cgroup      （使える量を絞る: メモリ・CPU・プロセスの数）
           + rootfs      （/ を別のディレクトリに付け替える: pivot_root）
```

結果（2026-12-18）:

- `make test` 12/12（3 回続けて）。テストは `go vet`・`go test -race`、`lab-priv` の root で動かすコンテナのテストです。
- `tests/mutants.sh`: わざと誤りを入れた 5 つの版は、どれも失敗しました。

## 読む順番

```
  0 docs/container_basics.md（この資料）
  1 前提: p23 の docs/supervisor_basics.md（PID 1・ゾンビ・プロセスグループ）、p18（番地の世界）、p21（マウントとファイルシステム）
  2 main.go（2 つの役: run と init）→ run.go（ホストの側）→ cgroup.go → init.go（コンテナの側）
  3 tests/make_rootfs.sh → tests/cgroup_setup.sh → tests/run_tests.sh → tests/mutants.sh → examples/run_observe.sh
```

```sh
docker compose --profile priv run --rm --user root lab-priv bash -c 'cd projects/p11-container && make test'
```

root で動かすのは、マウント・pivot_root・ホスト名・cgroup の書き込みに、権限（`CAP_SYS_ADMIN`）が要るからです。`lab-priv` は一般のユーザー（learner）で起動するので、`cap_add` で足した権限は root でないと効きません【観測（learner では unshare が EPERM だった）】。

## 1. 起動の流れ

```
  ホスト（ctr run、PID 81）
   1. /sys/fs/cgroup/ctr-81 を作り、memory.max などを書く
   2. clone（NEWPID | NEWNS | NEWUTS | NEWIPC、CLONE_INTO_CGROUP で ctr-81 に入れる）
        └─> 子（新しい namespace の中で PID 1。ホストからは PID 88）
             /proc/self/exe init …（= ctr 自身を exec し直す）
             3. / を private に → rootfs を bind mount → pivot_root → /proc をマウント → 古い / を外す
             4. sethostname → コマンドに exec（コマンドが PID 1 になる）
   5. 子を待つ → memory.events・pids.events を読む → cgroup を消す
```

- **自分自身を exec し直す理由**: namespace は clone で作り、その中で最初に動くのは新しく exec されたプログラムです。Go のプログラムは複数のスレッドで動くので、fork の後に exec せずに Go のコードを続けられません。そこで、`ctr init` として起動し直し、namespace の中の準備を init の側で行います。runc も同じ形です。
- **CLONE_INTO_CGROUP**: 子を、作った瞬間から cgroup に入れます（Go の `SysProcAttr.UseCgroupFD`）。後から `cgroup.procs` に書く方法では、書くまでの間、子が上限なしで動きます。

## 2. namespace: 見え方を分ける

テスト 10 と観測 3 で、ホストからコンテナのプロセスを見ました【観測】:

```
ホストでの PID: 88
NSpid:	88	1                  ← ホストでの番号と、コンテナの中での番号（1）
/proc/88/root から見えるもの: bin dev lib probe proc tmp usr
pid  中 pid:[4026532984]       ホスト pid:[4026532710]
mnt  中 mnt:[4026532979]       ホスト mnt:[4026532707]
uts  中 uts:[4026532980]       ホスト uts:[4026532708]
ipc  中 ipc:[4026532983]       ホスト ipc:[4026532709]
net  中 net:[4026532712]       ホスト net:[4026532712]   ← 作っていないので同じ
```

- コンテナの中のプロセスは、ホストから見れば **ふつうのプロセスの 1 つ** です（PID 88）。中では、PID namespace が番号を 1 から数え直すので、PID 1 に見えます。
- namespace の番号（`pid:[4026532984]`）が違えば、別の namespace です。net は作っていないので、ホストと同じ番号でした。
- 【観測】中から見た cgroup は `0::/ctr-50` で、ホストの側の cgroup の名前が見えました。cgroup namespace を作っていないからです。Docker は cgroup namespace を作るので、このリポジトリの `lab` コンテナの中では `0::/` に見えます（p17 の観測）。

### namespace がないと何が起きるか

【観測】`tests/mutants.sh` で UTS namespace を作らない版にすると、`sethostname("box")` が、外の `lab-priv` コンテナのホスト名まで box に変えました（テストのコンテナは使い捨て）。namespace は「変えても外に漏れない」ための仕組みです。

## 3. rootfs: pivot_root と chroot

```
  chroot("/tmp/rootfs")                    pivot_root("/tmp/rootfs", "/tmp/rootfs/.oldroot")
  このプロセスの「/ の見え方」だけを変える   マウントの表の / そのものを入れ替える
  ホストの / はマウントとして残る             古い / は /.oldroot に移り、次に umount で外す
  → 権限があれば抜け出せる                    → 外した後は、ホストのファイルにたどる道がない
```

この解答の手順（`init.go`）:

1. `/` のマウントを private にする（この後のマウントがホストに伝わらないように）
2. rootfs を自分自身の上に bind mount する（pivot_root は、新しい `/` がマウントポイントであることを求める）
3. `pivot_root(rootfs, rootfs/.oldroot)` → `chdir("/")`
4. `/proc` をマウントする（この PID namespace の proc。ホストの `/proc` のままだと、ホストのプロセスが見える）
5. `/.oldroot` を `MNT_DETACH` で外して、ディレクトリを消す

【観測】コンテナの中から見たマウントの表は、2 行だけでした。

```
/tmp/tmp.mh2CW9UVNq/rootfs / overlay
/ /proc proc
```

【観測】`tests/mutants.sh` で手順 5 を消すと、中から `/.oldroot` が見え、その下からホストの全部をたどれました（テスト 4 が「visible」で失敗）。最初のテストはこの誤りを見逃していました。中の `/` の中身を、ホストから見た rootfs の中身と比べていたので、両方に `.oldroot` があって一致したためです。中から `/.oldroot` を探すテストを足しました。

### 実物: runc 1.2.0 の pivotRoot

`libcontainer/rootfs_linux.go`（1305 行。`labs/oss/runc-1.2.0/`。github.com から取得。SHA-256 の先頭は 29bda7def737b0cc）:

```go
	// While the documentation may claim otherwise, pivot_root(".", ".") is
	// actually valid. What this results in is / being the new root but
	// /proc/self/cwd being the old root. Since we can play around with the cwd
	// with pivot_root this allows us to pivot without creating directories in
	// the rootfs. Shout-outs to the LXC developers for giving us this idea.
	...
	if err := unix.Fchdir(newroot); err != nil {
	...
	if err := unix.PivotRoot(".", "."); err != nil {
	...
	if err := unix.Fchdir(oldroot); err != nil {
	...
	// Make oldroot rslave to make sure our unmounts don't propagate to the
	// host (and thus bork the machine). We don't use rprivate because this is
	// known to cause issues due to races ...
	if err := mount("", ".", "", unix.MS_SLAVE|unix.MS_REC, ""); err != nil {
		return err
	}
	// Perform the unmount. MNT_DETACH allows us to unmount /proc/self/cwd.
	if err := unmount(".", unix.MNT_DETACH); err != nil {
```

| | この解答 | runc |
|---|---|---|
| 古い / の置き場所 | rootfs の中に `.oldroot` を作る | `pivot_root(".", ".")` で、ディレクトリを作らない（古い / は今のディレクトリとして残る） |
| 古い / を外す | `umount("/.oldroot", MNT_DETACH)` | 古い / に fchdir してから `umount(".", MNT_DETACH)` |
| 伝わり方 | 最初に `/` 全体を rprivate | 古い / を rslave（コメントに、rprivate だと競合で問題が出ると書いている） |

この解答の方法では、rootfs に `.oldroot` のディレクトリが残ります（中からは見えないが、ホストからは見える）。runc の方法は、rootfs を書き換えません。読むだけの rootfs でも使えます。

## 4. cgroup v2: 使える量を絞る

cgroup v2 は「ファイルシステムの形をした設定」です。ディレクトリを作ると cgroup が 1 つでき、中のファイルに書くと上限が決まります（`cgroup.go` の先頭の図）。

### 準備: プロセスのいる cgroup の下には、コントローラーを配れない

Docker のコンテナの中では、`/sys/fs/cgroup` は読むだけでマウントされていて、そこにはこのシェルたちがいます。cgroup v2 には「根を除き、プロセスのいる cgroup は、子の cgroup にコントローラーを配れない」という規則があります【仕様（cgroup-v2.rst の no internal process constraint）】。そこで `tests/cgroup_setup.sh` は次のことをします。

1. 書けるようにマウントし直す
2. 全員を葉の `host/` に移す
3. `memory`・`cpu`・`pids` を配る
4. 終わったら、全部を元に戻す

【観測】最初は `mount -o remount,rw` で書けるようにしました。後片付けの `remount,ro` は「mount point is busy」で失敗しました。`bind` を付けない remount は、cgroup2 のファイルシステム全体（Docker の VM で 1 つ）の設定を変えようとするためと考えられます【推測】。`remount,bind,rw`・`remount,bind,ro`（このマウント 1 つの印だけを変える）に直しました。後片付けの後、読むだけに戻り、`host/` と `ctr-*` が残っていないことを確かめました。

### 3 つの上限の観測

| 上限 | テスト | 結果【観測】 |
|---|---|---|
| `memory.max` = 32 MiB | 64 MiB に触る | SIGKILL で終わる（終了コード 137）。`memory.events` の `oom_kill` が 1。8 MiB なら動く |
| `cpu.max` = "50000 100000"（0.5 CPU） | 1500 ms のあいだ CPU を回す | 使えた CPU の時間 750〜795 ms（上限なしでは 1507〜1511 ms） |
| `pids.max` = 6 | sh が probe を 10 個起動する | fork が 1〜3 回断られ、dash は「Cannot fork」で終わる |

- **メモリ**: 上限を超えると、カーネルの OOM killer が、その cgroup の中のプロセスを選んで SIGKILL を送ります。殺されたプログラムには理由が分からないので、ctr は `memory.events` を読んで知らせます（Kubernetes の `OOMKilled` も、同じ情報から作られていると考えられる【推測】）。
- **CPU**: 100 ms ごとに 50 ms まで使ったら、残りの 50 ms は止められます（throttling）。遅くなるだけで、殺されはしません。
- **プロセスの数**: `pids.max` が数えるのは、スレッドを含むタスクです。Go の probe は 1 つで複数のスレッドを使うので、断られる回数が実行ごとに 1〜3 回と変わりました【観測】【推測（理由）】。

## 5. PID 1 と、コンテナの終わり

- コンテナの PID 1（ここでは、exec された sh）が終わると、カーネルは、同じ PID namespace の残りのプロセスを全部 SIGKILL で終わらせます【仕様（pid_namespaces(7)）】。【観測】テスト 9 では、sh が終わった後、3 秒眠るはずの probe たちがすぐに消え、全体が 19 ms で終わりました。
- この解答は、コマンドをそのまま PID 1 にしています。PID 1 になったコマンドが孤児を回収しなければ、ゾンビが残ります（p23 の 3 節）。Docker の `--init` は、tini を PID 1 に挟んでこれを防ぎます【簡略化】。

## 6. テスト自体の確認で分かったこと

- 【観測】`/dev/null` がない rootfs では、dash が `&` で起動するコマンドの標準入力を `/dev/null` にできず、起動に失敗しました。rootfs に `/dev/null` の装置ファイル（文字装置 1:3）を作りました。runc は `/dev` に tmpfs をマウントして、決まった装置を作ります。
- 【観測】「`/` を private にしない」誤りを入れても、テストは通りました。この `lab-priv` コンテナのマウントは、もともと全部 private（`/proc/self/mountinfo` に `shared:` の印が 0 個）なので、この環境では結果が変わりません。systemd が動くふつうの Linux では `/` は shared で、そこではこの 1 行がないと、コンテナの中のマウントがホストに現れます【推測（この環境では確かめられない）】。そのため、この誤りは `tests/mutants.sh` から外しました。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| namespace | namespace | カーネルの資源（PID・マウント・ホスト名など）の見え方を、プロセスの組ごとに分ける仕組み |
| cgroup | control group | プロセスの組ごとに、使える量（メモリ・CPU・タスクの数）を絞り、数える仕組み |
| rootfs | root filesystem | コンテナの / にするディレクトリ |
| pivot_root | pivot_root | マウントの表の / を入れ替えるシステムコール |
| 伝わり方 | mount propagation | あるマウントの変化が、別の namespace のマウントにも現れるか（shared・private・slave） |
| OOM killer | out-of-memory killer | メモリが足りないときに、プロセスを選んで殺すカーネルの仕組み |
| throttling | throttling | cpu.max を使い切った cgroup を、次の期間まで止めること |
