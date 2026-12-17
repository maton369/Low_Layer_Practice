# 進捗と再開情報

## 現在の状態（2026-12-17）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスがある
- 00-1・00-2: 完了
- 00-3 アセンブリ・呼び出し規約・スタックフレーム・gdb: Step 1〜8 を終えた（Step 9 は行わない）
- 進め方: 予測・実装・調査はエージェントが実演する。00-3 以降は理解度確認を行わず、学習者が読んで質問する（`AGENTS.md` §2）

## 00-3 の記録

| ファイル | 内容 |
|---|---|
| `00_computer_systems/00-3_principles.md` | Step 1〜3（予測 7 問のうち 2 問が外れ: Go の callee-saved、Rust の割り算の検査） |
| `00_computer_systems/DESIGN.md`、`exercises/00-3-asm/` | Step 4〜5 Build（AArch64 アセンブリ、テストは規約違反も検出） |
| `00_computer_systems/00-3_walkthrough.md` | Build・Read（Go の abi-internal.md）・Investigate（スタックバッファオーバーフロー）・Step 8（Go のレジスタ渡し） |
| `00_computer_systems/experiments/00-3/` | 観測と Investigate のスクリプト |
| `00_computer_systems/RESULTS.md`、`KEY_POINTS.md` | 計測と要点 |

## 次にやること

1. 学習者の承認を待つ。承認されたら 00-4（メモリ配置・アラインメント・CPU キャッシュと局所性）を始める。キャッシュは実行時間の差で観測する（00 の README の決定事項）

## 計画の追加（2026-12-17）

- AI Infrastructure / ML Systems のトラックを、別リポジトリの後続トラックとして計画に加えた（`docs/adr/0002-ai-infrastructure-track.md`、`docs/CURRICULUM.md` §5）。最初の AI 00 は、このリポジトリの 00 が終わった後に始める
- AI トラックの開始時に行うこと: 講義・OSS の版の調査、サンドボックス外での Metal・MLX・MPS の確認、演習の進め方の確認

## 未解決の疑問

- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
