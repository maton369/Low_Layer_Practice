# p11-container: 小さなコンテナランタイム（仕様の概要）

42 の Inception（コンテナを使う側）の代わりに、コンテナを作る側の原理を学ぶ独自の課題（`docs/42_MAPPING.md`）。**状態: 概要のみ。テスト・スターターは 02-9（namespace・cgroups）の時点で作る。`lab-priv` が必要。**

## 目的

Docker が何をしているかを、namespace（PID・マウント・UTS・ネットワーク）、cgroups（メモリ・CPU の上限）、rootfs の付け替え（pivot_root）の 3 つの仕組みに分けて、自分で組み立てて説明できるようにする。

## 前提と依存

- 前提: 02-9（namespace・cgroups）、02-1（fork・exec）
- 依存: なし（Go で書く。runc の読解と比べる）

## 仕様の範囲（予定）

- `ctr run <rootfs> <コマンド...>`: 新しい PID・マウント・UTS の namespace で、rootfs を `/` にしてコマンドを実行する
- `--memory <MiB>`・`--cpus <小数>`: cgroup v2 で上限を付ける
- 範囲外: イメージの取得、ネットワークの設定（発展）、OCI の仕様の完全な準拠

## テストの計画

コンテナの中で `echo $$`（PID 1）、`hostname`、`mount`、`/proc` の中身を確かめる。メモリの上限を超えると OOM で終わること。

## 説明できるか（予定）

1. コンテナの中のプロセスは、ホストからはどう見えるか（PID・`/proc`）
2. chroot と pivot_root の違い
3. cgroup のメモリの上限を超えたとき、誰が何を止めるか
