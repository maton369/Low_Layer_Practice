# r03-go_runtime: Go のランタイム

`docs/CURRICULUM.md` §8 の計画の、実物の読解（r 系列）の必修の課題（2026-12-19 の学習者の指示）。

**状態: 実演あり**。エージェントが読み・観測し、学習者は資料を読む（`AGENTS.md` §2 の学習者の選択）。

## 目的

goroutine・ネットワークの待ち・GC・map が、OS のスレッドとメモリの上でどう動くかを、Go のランタイムのソースで辿る。`go f()` から、別のスレッドで f が動くまでを説明できるようにする（計画 §8.3 の完了の条件）。

## 読む版

- Go **1.27.5**（2026-12-19 の最新の安定版。コンテナに入っている版と同じ）。ソースは、コンテナの `$(go env GOROOT)/src` を `labs/oss/go-1.27.5/src/` に写して読んだ（`scripts/fetch_oss.sh`）。
- linux/arm64。
- p27 で読んだ `runtime/chan.go` の `chansend`・`gopark` は、再掲しない（`projects/p27-go_workers/docs/workers_basics.md`）。

## 内容

| 資料 | 内容 |
|---|---|
| `docs/go_runtime.md` | G・M・P、`go f()` から f が動くまで、`findRunnable` の探す順、システムコールと P の受け渡し、割り込み、netpoller、状態の図 |
| `docs/gc_map.md` | GC の段階と write barrier、pacer（ヒープの目標）、map（SwissTable） |

| 実行 | 内容 |
|---|---|
| `make check` | 観測のプログラムの `gofmt`・`go vet`・ビルド |
| `examples/run_observe.sh` | スレッドの数・割り込み・schedtrace・gctrace の観測（`lab` のコンテナ。特権は要らない） |

```sh
docker compose run --rm lab bash -c 'cd /work/projects/r03-go_runtime && make check'
docker compose run --rm lab bash /work/projects/r03-go_runtime/examples/run_observe.sh
```

## 完了の条件（計画 §8.3）

`go f()` から、別のスレッドで f が動くまでを説明する。成果物は、G・M・P の状態の遷移の図と、GC の段階の図。
