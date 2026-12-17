# 進捗と再開情報

## 現在の状態（2026-12-17）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスがある
- モジュール 00（計算機システム）: 完了（00-1〜00-5）
- モジュール 01（データ構造とメモリ）: トピックを 7 つに分けた（`01_data_structures_and_memory/README.md`）。01-1 計算量と動的配列、01-2 連結リスト・スタック・キュー・リングバッファの Step 1〜8 を終えた（Step 9 は行わない）
- 進め方: 予測・実装・調査はエージェントが実演する。00-3 以降は理解度確認を行わず、学習者が読んで質問する（`AGENTS.md` §2）
- push は学習者が `!` で行う（サンドボックスが `~/.ssh` を読めないため）

## 01-2 の記録

| ファイル | 内容 |
|---|---|
| `01_data_structures_and_memory/01-2_principles.md` | Step 1〜3（予測 4 問。ランダムな順の連結リストは 1 要素 209 ns） |
| `01_data_structures_and_memory/DESIGN.md`、`exercises/01-2-ring/` | Step 4〜5 Build（Rust の固定長リングバッファ、`VecDeque` と照合） |
| `01_data_structures_and_memory/01-2_walkthrough.md` | Build・Read（Go の hchan、Rust の VecDeque）・Investigate（slice のキューの保持）・Step 8（Go 1.22 の slices.Delete） |
| `01_data_structures_and_memory/experiments/01-2/` | 観測と Investigate のプログラム |
| `01_data_structures_and_memory/RESULTS.md`、`KEY_POINTS.md` | 計測と要点 |

01-1 の記録は `01_data_structures_and_memory/README.md` の 01-1 の節から辿れる。

## 次にやること

1. 学習者の承認を待つ。承認されたら 01-3（ハッシュテーブル: 開番地法、Go の Swiss Table map、Rust の hashbrown）を始める

## 未解決の疑問

- この環境（M4 上の Docker VM）のキャッシュラインは 64 か 128 か。偽共有は 64 バイト単位、stride の曲がり角は 128 バイトで、どちらの説でも説明できない観測が残った（`00_computer_systems/00-4_walkthrough.md` §3）。ネイティブ環境のハードウェアカウンタがあれば確かめられる
- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
