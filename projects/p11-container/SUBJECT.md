# p11-container: 小さなコンテナランタイム

42 の Inception（コンテナを使う側）の代わりに、コンテナを作る側の原理を学ぶ独自の課題（`docs/42_MAPPING.md`）。`lab-priv` が必要。

**状態: 解答あり**（入門: `docs/container_basics.md`）。

**公開の条件**: 独自の課題なので、解答も公開する（エージェントが書く、各行のコメント付き）。

## 目的

Docker が何をしているかを、namespace（PID・マウント・UTS・IPC）、cgroups（メモリ・CPU・タスクの数の上限）、rootfs の付け替え（pivot_root）の 3 つの仕組みに分けて、自分で組み立てて説明できるようにする。

## 前提と依存

- 前提: p23-supervisor（PID 1・ゾンビ）、p18（番地の世界）、p21（マウント）、02-1（fork・exec）
- 依存: なし（Go の標準ライブラリだけ。runc の読解と比べる）

## 仕様

```
ctr run [--memory MiB] [--cpus 小数] [--pids 数] [--hostname 名前] <rootfs> <コマンド> [引数…]
```

- 新しい PID・マウント・UTS・IPC の namespace で、rootfs を `/`（pivot_root）にしてコマンドを実行する。コマンドは PID 1 になる
- `/proc` は、新しい PID namespace のものをマウントし直す。古い `/` は外し、中からたどれないようにする
- `--memory`・`--cpus`・`--pids`: cgroup v2 で上限を付ける（`memory.max`・`cpu.max`・`pids.max`）。子は clone の時点で cgroup に入れる
- 終了コードは、コマンドの終わり方（終了コード、またはシグナル n で 128 + n）。OOM で殺された、fork を断られた、を標準エラーに書く
- 終わったら cgroup を消す。マウントはホストに残さない

### 範囲外【簡略化】

イメージの取得（rootfs は `tests/make_rootfs.sh` が、このコンテナの dash とライブラリで作る）、ネットワーク・ユーザー・cgroup の namespace、`/dev` の装置（`/dev/null` だけを rootfs に作る）、PID 1 として孤児を回収する init、OCI の仕様への準拠。

## 完了条件

- `make test` がすべて通る（`lab-priv` の root で）
- 下の問いに答えられる

## テスト

`tests/run_tests.sh`（12 項目）。中の sh は PID 1、ホスト名は中だけで変わる、`/` は rootfs と同じで古い `/` が見えない、`/proc` に見えるのは自分だけ、終了コードが伝わる、メモリの上限で OOM（137）、0.5 CPU で CPU の時間がおよそ半分、タスクの上限で fork が断られる、ホストからは別の PID で NSpid に 1 がある、マウントと cgroup が残らない、引数の誤り。

`go vet ./...` と `go test -race .`（cpu.max の文字列、events の読み方）も通す。`tests/mutants.sh` は、解答にわざと誤りを入れた 5 つの版がそれぞれ失敗することを確かめる。

## 説明できるか

1. コンテナの中のプロセスは、ホストからはどう見えるか（PID・`/proc/<pid>/status` の NSpid・`/proc/<pid>/ns`）
2. chroot と pivot_root の違い。古い `/` を外し忘れると何が起きるか
3. cgroup のメモリの上限を超えたとき、誰が何を止めるか。CPU の上限を超えたときとの違いは
4. コンテナの PID 1 が終わると、中の残りのプロセスはどうなるか
5. 子を、起動した後で `cgroup.procs` に書いて入れる方法と、clone の時点で入れる方法の違い
6. なぜ ctr は、自分自身を `init` として exec し直すのか

## 発展

- ネットワークの namespace と veth の組（ホストとコンテナをつなぐ）
- cgroup namespace を作り、中から見た cgroup を `0::/` にする
- runc と同じ `pivot_root(".", ".")` の方法に変える（rootfs に `.oldroot` を作らない）
- PID 1 に、孤児を回収する小さな init（p23）を挟む

## 参考

- man: `namespaces(7)`、`pid_namespaces(7)`、`mount_namespaces(7)`、`pivot_root(2)`、`clone(2)`（`CLONE_INTO_CGROUP`）、`cgroups(7)`
- Linux の `Documentation/admin-guide/cgroup-v2.rst`
- runc 1.2.0 の `libcontainer/rootfs_linux.go`（`pivotRoot`）
