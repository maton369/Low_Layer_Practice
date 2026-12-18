# projects: 仕様から自分で実装する課題（42 型）

42 の課題を参考に、独自に設計した課題。各モジュールで原理を学んだ後に、仕様だけを手がかりに自分で設計・実装・検証する。42 との対応と分類は `docs/42_MAPPING.md`。

## 進め方（各モジュールとの違い）

- **解答はエージェントが書かない。** 学習者が `src/` を実装する。エージェントが用意するのは仕様（`SUBJECT.md`）、スターターコード（関数の宣言と空の定義）、テストと採点の仕組み、段階的なヒント（`HINTS.md`）だけ（2026-12-18 の学習者の指示。`AGENTS.md` §2）。
- ヒントは、学習者が求めた段階のものだけを示す。`HINTS.md` は段階 1（方向）→ 2（考え方）→ 3（具体的な手順）の順に並んでいる。自分で開くときも、1 段ずつ読む。
- テストが通ったら、`SUBJECT.md` の「説明できるか」の問いに自分の言葉で答え、「発展」の計測・比較を行う。テストの通過だけでは完了にしない。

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
