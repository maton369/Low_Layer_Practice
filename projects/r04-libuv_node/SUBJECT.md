# r04-libuv_node: libuv と Node.js

`docs/CURRICULUM.md` §8 の計画の、実物の読解（r 系列）の必修の課題（2026-12-19 の学習者の指示）。

**状態: 実演あり**。エージェントが読み・観測し、学習者は資料を読む（`AGENTS.md` §2 の学習者の選択）。

## 目的

JavaScript の `fs.readFile`・`http.createServer` から、C++ のバインディング、libuv、epoll とスレッドプールまでを辿る。イベントループの 1 周、`process.nextTick` とマイクロタスク、ストリームの背圧を、ソースと観測で説明できるようにする。

## 読む版

- **Node.js v22.24.0**（2026-12-07、v22 の最新。LTS「Jod」）と、その `deps/uv`（**libuv 1.51.0**）。
  - 手元の `node:22-slim` のイメージと同じ版で、観測とそろえるために選んだ。
  - 2026-12-19 の Active LTS は v26.15.1（libuv 1.52.1）。スワップが約 95% で、`AGENTS.md` §7 によりイメージの取得を避けたため、v26 は読んでいない。v22 と v26 の差は確かめていない。
- ソースは、読むファイルだけを `labs/oss/node-22.24.0/` に取った（`scripts/fetch_oss.sh`）。
- p25 で読んだ libuv 1.48 の `threadpool.c` と、p26 の自作のイベントループは、再掲しない（参照する）。

## 内容

| 資料 | 内容 |
|---|---|
| `docs/libuv_node.md` | 1 周の段、2 つの API の経路（JS → C++ → libuv → システムコール）、スレッドプールと io_uring、nextTick とマイクロタスク、背圧、p26 との差、観測 |

| 実行 | 内容 |
|---|---|
| `make check` | 観測のプログラムの構文の確かめ（`node --check`、`bash -n`） |
| `examples/run_observe.sh` | 動く順・`strace` でのスレッドとシステムコール・背圧の観測（`lab` のコンテナ） |

観測には、`node:22-slim` から node の実行ファイルだけを `labs/node22/node` に写して使う（`run_observe.sh` の先頭に手順）。

```sh
docker compose run --rm lab bash -c 'cd /work/projects/r04-libuv_node && make check'
docker compose run --rm lab bash /work/projects/r04-libuv_node/examples/run_observe.sh
```

## 完了の条件（計画 §8.3）

2 つの API の経路を、JS → C++ → libuv → システムコールの順に示す。成果物は、1 周の図と、p26 の自作のループとの差の表。
