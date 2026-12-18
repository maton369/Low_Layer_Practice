# 進捗と再開情報

## 現在の状態（2026-12-18）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスがある
- モジュール 00・01: 完了
- モジュール 02（OS）: トピックを 9 つに分けた（`02_operating_systems/README.md`）。02-1 Unix のプロセスとファイル（xv6 util lab、131/131）の Step 1〜8 を終えた
- 6.1810 の lab の解答は `labs/xv6-labs-2025` にだけ置く（公開しない）。課題の Makefile に `-march=rv64gc` を足す修正が必要（README に記載）
- 進め方: 予測・実装・調査はエージェントが実演する。00-3 以降は理解度確認を行わず、学習者が読んで質問する（`AGENTS.md` §2）
- 2026-12-18 に、42 のカリキュラムを参考にした `projects/` を追加した（`docs/42_MAPPING.md`、`projects/README.md`）。p01〜p08 は仕様・スターター・テストあり（`make validate` で確認済み）、p09〜p16 は仕様の概要のみ。`projects/` だけは解答を書かない（`AGENTS.md` §2）
- push はエージェントがサンドボックスの外で実行する（毎回、承認の確認が出る）

## 次にやること

1. 学習者の承認を待って 02-2（システムコール、syscall lab）を始める
2. `projects/` は学習者が取り組む。p01 から。質問にはヒントの段階に従って答える
3. p09〜p16 のテストとスターターは、前提のモジュールに着いたときに作る（`projects/README.md` の一覧）

## 未解決の疑問

- この環境（M4 上の Docker VM）のキャッシュラインは 64 か 128 か。偽共有は 64 バイト単位、stride の曲がり角は 128 バイトで、どちらの説でも説明できない観測が残った（`00_computer_systems/00-4_walkthrough.md` §3）。ネイティブ環境のハードウェアカウンタがあれば確かめられる
- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
