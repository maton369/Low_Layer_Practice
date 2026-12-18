# p44-git_history: 変更の理由を履歴から調べる

2026-12-18 の外部の評価（`docs/adr/0002-curriculum-review.md`）で「早くから入れるべき」とされた分野を、projects の形で足した課題。学習の順番は p08 の次（`projects/README.md`）。

**状態: 実演あり**。エージェントが実演し、学習者は `docs/git_history.md` を読む。

## 目的

コードだけでは分からない「なぜこう書いてあるか」を、git の履歴（コミットと、その説明・差分）から見つけられるようにする。どのコミットで動きが変わったかを、二分探索で特定できるようにする。10（OSS 開発）と 08（性能の悪化の調査）の前提。

## 前提

- git の基本（commit・log・diff）、p07-pipex（dash の evalpipe を読んだ）

## 内容

| 節 | 実演 | 題材 |
|---|---|---|
| 1 | `git blame` と、境界のコミット（`^`） | dash の evalpipe |
| 2 | `git log -L`（行の範囲の履歴）と、関数名で指定する方法の落とし穴 | dash の evalpipe・evalcommand |
| 3 | `git log -S`・`-G`（文字列が入った・消えたコミット） | dash の vfork |
| 4 | このリポジトリで、直した理由を見つける | p01 の Makefile |
| 5 | `git bisect run`（どのコミットで壊れたか） | 練習用に作ったリポジトリ |

## 実行

```sh
docker compose run --rm lab bash scripts/fetch_oss.sh            # dash のリポジトリを labs/oss/dash.git に取得
docker compose run --rm lab bash projects/p44-git_history/demo/run_demo.sh
```

## 説明できるか

1. blame の `^` は何を意味するか。そのとき、その行が本当に書かれたのはいつか分かるか
2. blame で見えるコミットと、`log -L` で見えるコミットの数が違うのはなぜか
3. `log -S` と `log -G` の違いは何か
4. 40 コミットの bisect が約 5 回の判定で終わるのはなぜか。判定の終了コード 125 は何のためにあるか
5. 性能の悪化を bisect で探すとき、判定のばらつきにどう対処するか
