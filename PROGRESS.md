# 進捗と再開情報

## 現在の状態（2026-12-17）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスがある
- 00-1〜00-3: 完了。00-3 は commit 済み（`fcb9faa`）。push は学習者が `!` で行う
- 00-4 メモリ配置・アラインメント・CPU キャッシュと局所性: Step 1〜8 を終えた（Step 9 は行わない）。commit 済み（push は学習者が `!` で行う）
- 進め方: 予測・実装・調査はエージェントが実演する。00-3 以降は理解度確認を行わず、学習者が読んで質問する（`AGENTS.md` §2）

## 00-4 の記録

| ファイル | 内容 |
|---|---|
| `00_computer_systems/00-4_principles.md` | Step 1〜3（予測 6 問。stride の曲がり角は 128 バイトで getconf の 64 と食い違い） |
| `00_computer_systems/DESIGN.md`、`exercises/00-4-matmul/` | Step 4〜5 Build（行列積。ブロック化は ikj より速くならなかった） |
| `00_computer_systems/00-4_walkthrough.md` | Build・Read（Go runtime のパディング）・Investigate（偽共有）・Step 8（crossbeam の CachePadded） |
| `00_computer_systems/experiments/00-4/` | 観測と Investigate のプログラム |
| `00_computer_systems/RESULTS.md`、`KEY_POINTS.md` | 計測と要点 |

## 次にやること

1. 学習者の承認を待つ。承認されたら 00-5（コンパイル・リンク・ELF・ABI・FFI・name mangling と vtable）を始める。00 の最後のトピック

## 計画の追加（2026-12-17）

- AI Infrastructure / ML Systems のトラックを、別リポジトリの後続トラックとして計画に加えた（`docs/adr/0002-ai-infrastructure-track.md`、`docs/CURRICULUM.md` §5）。最初の AI 00 は、このリポジトリの 00 が終わった後に始める
- AI トラックの開始時に行うこと: 講義・OSS の版の調査、サンドボックス外での Metal・MLX・MPS の確認、演習の進め方の確認

## 未解決の疑問

- この環境（M4 上の Docker VM）のキャッシュラインは 64 か 128 か。偽共有は 64 バイト単位、stride の曲がり角は 128 バイトで、どちらの説でも説明できない観測が残った（`00_computer_systems/00-4_walkthrough.md` §3）。ネイティブ環境のハードウェアカウンタがあれば確かめられる
- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
