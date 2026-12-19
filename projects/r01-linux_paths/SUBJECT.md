# r01-linux_paths: Linux カーネルの処理経路

`docs/CURRICULUM.md` §8 の計画の、実物の読解（r 系列）の必修の最初の課題（2026-12-19 の学習者の指示）。

**状態: 実演あり**。エージェントが読み・観測し、学習者は資料を読む（`AGENTS.md` §2 の学習者の選択）。

## 目的

xv6（p17〜p24）で学んだ仕組みが、実際の Linux でどう大きくなっているかを、4 つの経路で辿る。各経路を、決めた版のファイル・関数・行に対応づけ、実際に動いているカーネルで呼ばれることを確かめる。

## 読む版

- Linux **v7.3**（本流のタグ。2026-12-19 の最新の安定版は 7.3.9）。`scripts/fetch_oss.sh` で、必要なファイルだけを `labs/oss/linux-7.3/` に取る。
- CPU のアーキテクチャは **arm64**（観測するコンテナと同じ。xv6 の RISC-V とも形が近い）。
- 観測は、Docker Desktop の Linux VM（**7.0.14-linuxkit**、arm64）。読む版と違うので、観測に使う関数が 7.0 にもあることを確かめてから比べた。
- 比べる xv6: `labs/xv6-riscv`（MIT の公開のリポジトリ、コミット fa2ddcb、2026-11-05）。

## 内容

| 資料 | 経路 |
|---|---|
| `docs/linux_paths.md` | 全体。システムコールの入口（arm64）、4 つの経路の要約、xv6 との対応表、観測のまとめ |
| `docs/read.md` | `read(2)`: overlayfs → ext4 → ページキャッシュに当たる・外れる（先読み） |
| `docs/epoll.md` | `epoll_ctl` と `epoll_wait`: 待ち行列への登録、眠る、起こされる |
| `docs/fork_cow.md` | `fork` と COW: ページ表を写して書き込みを禁止し、書いたときに写す |
| `docs/sched.md` | スケジューラ（EEVDF）: 次に動かすタスクの選び方 |

| 実行 | 内容 |
|---|---|
| `make check` | 観測のプログラム（`examples/*.c`）を、Sanitizer 付きでビルドして動かす |
| `examples/run_observe.sh` | ftrace で 4 つの経路を観測する（特権のコンテナ） |

```sh
docker compose run --rm lab bash -c 'cd /work/projects/r01-linux_paths && make check'
docker compose --profile priv run --rm --user root lab-priv bash /work/projects/r01-linux_paths/examples/run_observe.sh
```

## 完了の条件（計画 §8.3）

4 つの経路を、ファイル・関数・行の単位で、v7.3 に対応づけて説明する。成果物は、4 つの経路の呼び出しの図と、xv6 との対応表。
