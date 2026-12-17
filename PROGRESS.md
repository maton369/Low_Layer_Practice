# 進捗と再開情報

## 現在の状態（2026-12-17）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスがある
- **モジュール 00（計算機システム）が完了した**（00-1〜00-5）。00-3 以降は commit 済み。push は学習者が `!` で行う
- 00-5 コンパイル・リンク・ELF・ABI・FFI: Step 1〜8 を終えた（Step 9 は行わない）
- 進め方: 予測・実装・調査はエージェントが実演する。00-3 以降は理解度確認を行わず、学習者が読んで質問する（`AGENTS.md` §2）

## 00-5 の記録

| ファイル | 内容 |
|---|---|
| `00_computer_systems/00-5_principles.md` | Step 1〜3（予測 7 問。BIND_NOW が既定、cgo は 28〜41 倍） |
| `00_computer_systems/DESIGN.md`、`exercises/00-5-elfread/` | Step 4〜5 Build（Go の ELF リーダー、`debug/elf` と照合） |
| `00_computer_systems/00-5_walkthrough.md` | Build・Read（`runtime/cgocall.go`）・Investigate（ABI の破壊）・Step 8（Rust の C-unwind） |
| `00_computer_systems/experiments/00-5/` | 観測と Investigate のスクリプト |
| `00_computer_systems/RESULTS.md`、`KEY_POINTS.md` | 計測と要点 |

## 次にやること

1. 学習者の承認を待つ。承認されたらモジュール 01（データ構造とメモリ）を始める（`docs/CURRICULUM.md`）
2. モジュール 00 が終わったので、AI トラックの AI 00（GPU Architecture）を始められる（`docs/CURRICULUM.md` §5）。別リポジトリ `/Users/maton/dev/ai-infrastructure-practice/` で、学習者が始めると言ったとき

## 計画の追加（2026-12-17）

- AI Infrastructure / ML Systems のトラックを、別リポジトリの後続トラックとして計画に加えた（`docs/adr/0002-ai-infrastructure-track.md`、`docs/CURRICULUM.md` §5）。最初の AI 00 は、このリポジトリの 00 が終わった後に始める
- AI トラックの開始時に行うこと: 講義・OSS の版の調査、サンドボックス外での Metal・MLX・MPS の確認、演習の進め方の確認

## 未解決の疑問

- この環境（M4 上の Docker VM）のキャッシュラインは 64 か 128 か。偽共有は 64 バイト単位、stride の曲がり角は 128 バイトで、どちらの説でも説明できない観測が残った（`00_computer_systems/00-4_walkthrough.md` §3）。ネイティブ環境のハードウェアカウンタがあれば確かめられる
- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
