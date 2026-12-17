# 進捗と再開情報

## 現在の状態（2026-12-17）

- フェーズ: 計画は承認済み。Docker 環境は構築・検証済み（結果は `docs/adr/0001-learning-environment.md`）
- 現在のトピック: 00-1 整数の表現・ビット演算・エンディアン・文字エンコーディング（`00_computer_systems/README.md`）
- 完了したステップ: トピックの提示、Step 1（前提知識の確認）、Step 2（原理）、Step 3（予測は学習者の判断で省略し実行。結果は `RESULTS.md`）、Step 4（Mini-RFC は `DESIGN.md`）
- Step 5: 学習者は実装できず（理解度が低いと自己申告）、「実装を書いてもらい読解に進む」を選択。`wire.go` はエージェントが実装（テスト・Fuzzing 通過）。解説と Read（Go 標準ライブラリ varint.go、Issue #41185、ZigZag の機械語）は `00-1_walkthrough.md`
- 注意: 学習者は Build を自力で完了していない。Step 9 の理解度確認では、実装を見ずに varint のエンコード・デコードを手で追えるかを必ず確かめる
- 決定: キャッシュの実験は実行時間の差で観測する。Bomb / Attack Lab は arm64 で動く独自演習に置き換える

## 次にやること

1. Step 7 計測は完了（`RESULTS.md`）。仮説 3（wire と stdlib は同じ速度）が棄却された → `EXERCISES.md` の「00-1 Investigate」を学習者が行う
   - エージェントは原因を実験で確認済み。答えは学習者に見せないため、このリポジトリには書かない
2. その後 Step 8（実務接続）→ Step 9（理解度確認。実装を見ずに varint を手で追えるか）
3. 未提出: `00-1_predictions.md` 末尾の振り返り（学習者が後で書くと言った）

## 未解決の疑問

- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
