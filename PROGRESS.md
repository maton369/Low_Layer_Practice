# 進捗と再開情報

## 現在の状態（2026-12-17）

- フェーズ: 計画は承認済み。Docker 環境は構築・検証済み（結果は `docs/adr/0001-learning-environment.md`）
- 現在のトピック: 00-1 整数の表現・ビット演算・エンディアン・文字エンコーディング（`00_computer_systems/README.md`）
- 完了したステップ: トピックの提示
- 決定: キャッシュの実験は実行時間の差で観測する。Bomb / Attack Lab は arm64 で動く独自演習に置き換える

## 次にやること

1. 00-1 Step 1: 学習者が `00_computer_systems/00-1_prereq.md` に回答する → エージェントが確認結果を追記し、Step 2（原理）の範囲を決める

## 未解決の疑問

- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
