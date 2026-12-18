# projects: 仕様から自分で実装する課題（42 型）

42 の課題を参考に、独自に設計した課題。各モジュールで原理を学んだ後に、仕様だけを手がかりに自分で設計・実装・検証する。42 との対応と分類は `docs/42_MAPPING.md`。

## 進め方

- **解答はエージェントが書き、学習者が読んで学ぶ**（2026-12-18 の学習者の指示。最初の「解答は書かない」から変更。`AGENTS.md` §2）。
- 解答の C ファイルには、各関数の処理の流れを Mermaid の図で行コメントに書く。書き方は VS Code 拡張 [Mermaid Islands](https://marketplace.visualstudio.com/items?itemName=primenumber.mermaid-islands) の `// mermaid` 〜 `// end-mermaid` で、拡張を入れるとエディタ上でコメントの上に図が表示される（C では `//` だけが対象。`/* */` の中は描画されない）。`make diagrams` で同じ図を `docs/diagrams.md` にもまとめる（GitHub で表示できる）。
- 試行中: 1 ファイルずつ書いて学習者が確認する。最初の 1 ファイルは `p01-libft/src/mem.c`。
- 読み終えたら、`SUBJECT.md` の「説明できるか」の問いと「発展」の計測・比較に取り組む。`HINTS.md` は、自分で考えてから解答を読むときの手がかりとして残す。

## 実行

すべてコンテナ内で行う。

```sh
docker compose run --rm lab bash -c 'cd projects/p01-libft && make test'
```

| ターゲット | 内容 |
|---|---|
| `make` | `src/` をビルドする（ライブラリまたは実行ファイル） |
| `make test` | テストを ASan・UBSan 付きでビルドして実行する |
| `make validate` | テスト自体の確認（スターターのままでテストが失敗すること、参照用の実装がある課題ではテストが通ること）。採点の仕組みを変えたときに使う |
| `make diagrams` | `src/` のコメントの Mermaid 図を `docs/diagrams.md` にまとめる（p01 から順に追加） |
| `make clean` | 生成物を消す |

C のフラグは `AGENTS.md` §4 と同じ（`-std=c17 -Wall -Wextra -Wpedantic -Werror` と ASan・UBSan）。共通の設定は `common.mk`。

## 課題の構成

```
pNN-name/
├── SUBJECT.md   仕様: 目的・前提・依存・入出力・完了条件・使える関数・説明できるかの問い・発展
├── HINTS.md     段階的なヒント
├── Makefile
├── include/     公開するヘッダ（関数の宣言。変更しない）
├── src/         学習者が実装する（スターターは空の定義）
└── tests/       テストと採点（変更しない）
```

先の課題で作ったものを後の課題で使う（例: `p07-pipex` は `p01-libft` のライブラリをリンクする）。使い方は各 `SUBJECT.md` の「依存」。

## 一覧

| 課題 | 前提 | 状態 |
|---|---|---|
| [p01-libft](p01-libft/SUBJECT.md) | 00、01-1・01-2 | 仕様・テストあり |
| [p02-ft_printf](p02-ft_printf/SUBJECT.md) | p01 | 仕様・テストあり |
| [p03-get_next_line](p03-get_next_line/SUBJECT.md) | p01、02-1 | 仕様・テストあり |
| [p04-hexdump](p04-hexdump/SUBJECT.md) | p01、00-1、00-5 | 仕様・テストあり |
| [p05-push_swap](p05-push_swap/SUBJECT.md) | p01、01-4 | 仕様・テストあり |
| [p06-malloc](p06-malloc/SUBJECT.md) | p01、01-7、00-5 | 仕様・テストあり |
| [p07-pipex](p07-pipex/SUBJECT.md) | p01、p03、02-1 | 仕様・テストあり |
| [p08-minitalk](p08-minitalk/SUBJECT.md) | p01、02 のシグナル | 仕様・テストあり |
| [p09-minishell](p09-minishell/SUBJECT.md) | p07、02 | 仕様の概要のみ |
| [p10-philosophers](p10-philosophers/SUBJECT.md) | 03 | 仕様の概要のみ |
| [p11-container](p11-container/SUBJECT.md) | 02（namespace・cgroups） | 仕様の概要のみ |
| [p12-webserv](p12-webserv/SUBJECT.md) | 04 | 仕様の概要のみ |
| [p13-packet_parser](p13-packet_parser/SUBJECT.md) | 04 | 仕様の概要のみ |
| [p14-raytracer](p14-raytracer/SUBJECT.md) | 00-2 | 仕様の概要のみ（任意） |
| [p15-strace](p15-strace/SUBJECT.md) | 02 | 仕様の概要のみ |
| [p16-ping](p16-ping/SUBJECT.md) | 04 | 仕様の概要のみ |
