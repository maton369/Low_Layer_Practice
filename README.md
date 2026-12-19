# Low Layer Practice

Go / TypeScript で Web アプリを作ってきたエンジニアが、標準ライブラリ・ランタイム・OS・CPU・メモリ・ネットワーク・ストレージ・分散システムの内部を理解するための学習リポジトリ。

## 目的

- AI が生成したコードを自力で読解・評価・修正できる
- 未知のコードベースでも処理経路とモジュール間の関係を追跡できる
- コードからランタイム・OS・ハードウェアまでの処理を説明できる
- 性能問題や障害を計測によって解決できる
- 既存 OSS に機能追加・バグ修正・性能改善を行える
- AI が使えなくても、公式ドキュメントとソースコードから開発を続けられる

CS 全般を広く、バックエンド・インフラ・SRE に関わる領域を深く学ぶ（T 字型）。評価するのは実装物の数ではなく、未知の問題に知識を応用できるかどうか。

## 使用言語

C、C++、Rust、Go。役割分担は `docs/CURRICULUM.md` を参照。

## 環境構築

前提: Docker Desktop（または互換の Docker Engine）と Docker Compose v2。

```sh
docker compose build                   # 初回のみ。ツールチェーンの版は Dockerfile に固定
docker compose run --rm lab            # 普段の演習用シェル
docker compose --profile priv run --rm lab-priv   # namespace / cgroup / perf の実験だけ
docker compose run --rm lab scripts/verify-env.sh # 環境の動作確認
```

環境の選定理由と、Docker で観測できないものは `docs/adr/0001-learning-environment.md`。

大学の課題コードは `labs/` に clone する（git 管理外）。各講義は解答の公開を禁止している。条件は `docs/SOURCES.md`。

## ロードマップ

学習順序・依存関係・目標レベルは `docs/CURRICULUM.md`。概要:

```
00 計算機システム → 01 データ構造とメモリ → 02 OS → 03 並行処理とランタイム
  → C++ ブリッジ → 04 ネットワーク → 05 ストレージと DB → 07 分散システム
  → 08 性能と信頼性 → 10 OSS 開発
09 セキュリティと正しさ: 全モジュールで横断して扱う
06 コンパイラと VM: 発展（05 以降に任意で）
projects/: 仕様から自分で実装する課題（42 型）。前提のモジュールを終えたものから並行して取り組む
r・v 系列: 実際のソフトウェアの実装と脆弱性を読む課題（計画のみ。docs/CURRICULUM.md §8）
```

## 文書

| ファイル | 内容 |
|---|---|
| `AGENTS.md` | 学習・実装・レビューの共通ルール（エージェント向け） |
| `PROGRESS.md` | 進捗と再開情報 |
| `docs/CURRICULUM.md` | 学習順序・依存関係・各モジュールの根拠と対応表 |
| `docs/SOURCES.md` | 大学教材・企業事例・OSS の参照情報 |
| `docs/SKILL_MATRIX.md` | 理解度（Level 0〜5）と目標 |
| `docs/adr/` | 設計判断の記録 |
| `NN_<module>/` | 各モジュールの `README.md`（目標）、`DESIGN.md`（Mini-RFC）、`EXERCISES.md`、`RESULTS.md` |
| `projects/` | 42 のカリキュラムを参考にした、仕様から自分で実装する課題（`projects/README.md`、対応表は `docs/42_MAPPING.md`） |
