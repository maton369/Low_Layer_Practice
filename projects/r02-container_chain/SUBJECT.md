# r02-container_chain: コンテナの実行の連鎖

`docs/CURRICULUM.md` §8 の計画の、実物の読解（r 系列）の必修の課題（2026-12-19 の学習者の指示）。

**状態: 実演あり**。エージェントが読み・観測し、学習者は資料を読む（`AGENTS.md` §2 の学習者の選択）。

## 目的

`docker run` から、プロセスが namespace の中で動き出すまでを、dockerd → containerd → shim → runc → runc init の段に分けて辿る。各段で、どの部品が、どのシステムコールを呼ぶかを示す。p11 で自作した小さなコンテナランタイムとの差を説明できるようにする。

## 読む版（Docker Desktop で実際に動いているものと同じ）

| 部品 | 版 | タグのコミット |
|---|---|---|
| Docker Engine（dockerd） | 29.9.2 | moby `docker-v29.9.2` = 0367cbe |
| containerd・containerd-shim-runc-v2 | v2.4.2 | b7a2526 |
| runc | 1.5.2 | 29dd3dc |

【観測】`docker version` が返したコミットと、各リポジトリのタグのコミットが一致した（2026-12-19）。ソースは、`--depth 1 --filter=blob:none --sparse` で取り、読むファイルだけを取り出した（`scripts/fetch_oss.sh`）。

## 内容

| 資料 | 内容 |
|---|---|
| `docs/container_chain.md` | 全体。段ごとの部品・通信・システムコール、プロセスの親子と fd の受け渡しの図、観測の時系列、p11 との差 |
| `docs/runc_init.md` | runc の中。`runc create` → `runc init`（nsexec の 3 つの段）→ root ファイルシステム → exec の fifo → `runc start` |

| 実行 | 内容 |
|---|---|
| `make test` | 記録の要約のスクリプト（`examples/summarize.sh`）のテスト（コンテナの中） |
| `examples/run_observe.sh` | `docker run` を 1 回動かし、VM の中のプロセスの生成と namespace のシステムコールを ftrace で記録する（ホストの Mac から） |

```sh
docker compose run --rm lab bash -c 'cd /work/projects/r02-container_chain && make test'
bash projects/r02-container_chain/examples/run_observe.sh
```

## 完了の条件（計画 §8.3）

各段で、どの部品が何のシステムコールを呼ぶかを示す。成果物は、プロセスの親子と fd の受け渡しの図と、p11 の自作との差の表。
