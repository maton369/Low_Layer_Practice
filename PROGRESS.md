# 進捗と再開情報

## 現在の状態（2026-12-17）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスを追加
- 00-1 整数の表現・ビット演算・エンディアン・文字エンコーディング: 完了
- 00-2 浮動小数点: Step 1〜9 を終えた。Step 9 は 4 問中 1 問正解で理解が不十分
- 進め方: 学習者の選択で、予測・実装・調査はエージェントが実演する（`AGENTS.md` §2）。00-2 の Step 9 の後に見直しを提案したが、学習者は「今のまま続ける」を選んだ

## 00-2 の記録

| ファイル | 内容 |
|---|---|
| `00_computer_systems/00-2_prereq.md` | Step 1 |
| `00_computer_systems/00-2_principles.md` | Step 2 |
| `00_computer_systems/experiments/00-2/` | Step 3 の実験、Investigate、Issue #81589 の確認 |
| `00_computer_systems/DESIGN.md`、`exercises/00-2-floatbits/` | Step 4〜5（Rust） |
| `00_computer_systems/00-2_walkthrough.md` | Build の解説、Read（Rust の next_up・total_cmp）、Investigate、Step 8 |
| `00_computer_systems/RESULTS.md` | 計測と観測 |
| `00_computer_systems/KEY_POINTS.md` | 00-1・00-2 の要点カード（定着の確認用） |

Step 9: Q2（0.1 + 0.2 の理由）のみ正解。varint のバイト数（3 回目）、JSON の大きな整数、FMA のアーキテクチャ差は「わからない」。

## 次にやること

1. 00-3 を始める。Step 1 の選択式に `KEY_POINTS.md` の問題を 1〜2 問混ぜる
   - 進め方は学習者が「今のまま続ける」を選んだ（2026-12-17、00-2 の Step 9 の後）。エージェントから進め方の変更を再提案しない

## 計画の追加（2026-12-17）

- AI Infrastructure / ML Systems のトラックを、別リポジトリの後続トラックとして計画に加えた（`docs/adr/0002-ai-infrastructure-track.md`、`docs/CURRICULUM.md` §5）。最初の AI 00 は、このリポジトリの 00 が終わった後に始める
- AI トラックの開始時に行うこと: 講義・OSS の版の調査、サンドボックス外での Metal・MLX・MPS の確認、演習の進め方の確認

## 未解決の疑問

- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
