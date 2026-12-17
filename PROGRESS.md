# 進捗と再開情報

## 現在の状態（2026-12-17）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスがある
- モジュール 00（計算機システム）: 完了（00-1〜00-5）
- **モジュール 01（データ構造とメモリ）: 完了**（01-1〜01-7）。01-7 メモリアロケーションと所有権の Step 1〜8 を終えた（Step 9 は行わない）
- 進め方: 予測・実装・調査はエージェントが実演する。00-3 以降は理解度確認を行わず、学習者が読んで質問する（`AGENTS.md` §2）
- push は学習者が `!` で行う（サンドボックスが `~/.ssh` を読めないため）

## 01-7 の記録

| ファイル | 内容 |
|---|---|
| `01_data_structures_and_memory/01-7_principles.md` | Step 1〜3（予測 6 問。glibc の動的な mmap のしきい値を確認、最初の修正は RSS を下げなかった） |
| `01_data_structures_and_memory/DESIGN.md`、`exercises/01-7-pool/` | Step 4〜5 Build（C のプールとアリーナ、ASan の毒） |
| `01_data_structures_and_memory/01-7_walkthrough.md` | Build・Read（Go の malloc.go と大きさの区分）・Investigate（断片化で RSS が下がらない）・Step 8（Go のアリーナの提案） |
| `01_data_structures_and_memory/experiments/01-7/` | 観測と Investigate のプログラム |
| `01_data_structures_and_memory/RESULTS.md`、`KEY_POINTS.md` | 計測と要点。01-1 の未確認事項 2 件に追記 |

01-1〜01-6 の記録は `01_data_structures_and_memory/README.md` の各節から辿れる。

## 次にやること

1. 学習者の承認を待つ。承認されたらモジュール 02（OS: システムコール・プロセス・仮想メモリ・ファイル・namespace・cgroups、MIT 6.1810 の xv6 lab）を始める（`docs/CURRICULUM.md`）。最初にトピックの分け方と、xv6-labs の取得（`labs/` へ clone、`docs/adr/0001` の未確認事項）を確かめる

## 未解決の疑問

- この環境（M4 上の Docker VM）のキャッシュラインは 64 か 128 か。偽共有は 64 バイト単位、stride の曲がり角は 128 バイトで、どちらの説でも説明できない観測が残った（`00_computer_systems/00-4_walkthrough.md` §3）。ネイティブ環境のハードウェアカウンタがあれば確かめられる
- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
