# 進捗と再開情報

## 現在の状態（2026-12-17）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）
- 00-1 整数の表現・ビット演算・エンディアン・文字エンコーディング: **Step 1〜9 を終えた。次のトピックへの承認待ち**
- 進め方: 学習者の選択で、予測・実装・調査はエージェントが実演する（`AGENTS.md` §2）

## 00-1 の記録

| ファイル | 内容 |
|---|---|
| `00_computer_systems/00-1_prereq.md` | Step 1 前提確認と結果 |
| `00_computer_systems/00-1_principles.md` | Step 2 原理 |
| `00_computer_systems/00-1_predictions.md` | Step 3（予測は省略。振り返り欄は未記入） |
| `00_computer_systems/DESIGN.md` | Step 4 Mini-RFC |
| `00_computer_systems/exercises/00-1-wire/` | Step 5 実装（エージェント）とテスト・ベンチマーク |
| `00_computer_systems/00-1_walkthrough.md` | 実装の解説、Read（encoding/binary、Issue #41185）、Investigate の解説 |
| `00_computer_systems/RESULTS.md` | Step 3・7 の観測と計測、Investigate の数値 |
| `00_computer_systems/README.md` | Step 8 実務への接続 |

Step 9（選択式 4 問）: 3 問正解。varint の符号化（128 → `80 01`）は「わからない」で、チャットで解説した。SKILL_MATRIX の該当項目を 0 → 1 に更新。

## 次にやること

1. 学習者の承認を得て、00-2 浮動小数点を始める（`00_computer_systems/README.md` のトピック表）
2. 00-2 の Step 1 で、varint の符号化を 1 問だけ再確認する

## 未解決の疑問

- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
