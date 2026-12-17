# ADR 0002: AI Infrastructure / ML Systems の学習を別リポジトリの後続トラックにする

- 状態: 提案（2026-12-17）
- 関連: `docs/CURRICULUM.md` §5

## 背景

- 学習者は、このリポジトリの計画に AI Infrastructure / ML Systems の実装学習（GPU アーキテクチャ、Metal カーネル、GPU メモリ管理、Tensor フレームワーク、Transformer、カーネル最適化、LLM 推論エンジン、分散計算、GPU スケジューラ、AI コンパイラ、信頼性、OSS 開発の 12 モジュール）を加えるよう指示した（2026-12-17）。
- その指示は、別リポジトリ `ai-infrastructure-practice/` の構成（`docs/ENVIRONMENT.md` を含む）を指定している。
- このリポジトリの規約と次の点が食い違う:

| 項目 | このリポジトリ（`AGENTS.md`） | AI トラックの指示 |
|---|---|---|
| 言語 | C・C++・Rust・Go | 加えて Python、Metal Shading Language、Objective-C++（metal-cpp）、CUDA・Triton |
| 実行環境 | Docker コンテナ内（Linux） | GPU 演習は macOS ネイティブ。Docker は CPU の分散処理と Linux の再現だけ |
| 副環境 | なし | 研究室の Linux + RTX 3080 / A4000（sudo なし、無断で設定を変えない） |

## 決定

1. AI トラックは別リポジトリ `ai-infrastructure-practice/`（ローカルでは `/Users/maton/dev/ai-infrastructure-practice/`。計画は同ディレクトリの `PLAN.md`）で進める。言語・環境・計測の規約はそのリポジトリの `AGENTS.md` に書く。
2. このリポジトリのモジュールを前提として、AI トラックのモジュールを途中から並行して始める。開始時期は `docs/CURRICULUM.md` §5 の表に従う。
3. 重複する内容はこのリポジトリの成果を再利用し、AI トラックでは GPU・AI に固有の部分だけを扱う（§5 の「重複の扱い」）。

## 理由

- 規約を 1 つのリポジトリに混ぜると、「実験は Docker 内」「GPU は macOS ネイティブ」のように、モジュールごとに例外を読み分ける必要が出る。
- AI トラックの多くは、このリポジトリの 00（キャッシュ・メモリ階層）、01（アロケータ）、03（並行処理・Backpressure）、04（HTTP・ストリーミング）、07（RPC・部分障害）、08（計測・SLO）を前提にする。前提を学ぶ前に始めると、GPU 固有の問題と一般的な問題を区別できない。
- 一方で、全モジュールの完了（約 700h）まで待つと AI トラックの開始が遅すぎるため、前提がそろったモジュールから並行して始める。

## 代替案

| 案 | 採らなかった理由 |
|---|---|
| このリポジトリに `ai_*` モジュールとして追加する | 上の規約の食い違い。公開範囲と環境が異なるものが混ざる |
| このリポジトリを全部終えてから始める | 開始が遅すぎる。00 の浮動小数点（FP16・BF16・FMA）のように、直後につなげると効果が大きい内容がある |
| 今すぐ AI トラックに切り替える | GPU の性能差をメモリ階層・キャッシュから説明するための 00-4 がまだ終わっていない |

## 未確認・開始時に行うこと

- 大学講義・公式資料・OSS の版とコミットの調査（AI トラックの `docs/SOURCES.md`）。この ADR の時点では行っていない。
- Mac の GPU 環境の確認。2026-12-17 にエージェントのサンドボックス内で確認した結果:
  - 確認できた: Xcode（`/Applications/Xcode.app`）、`metal` コンパイラ、`xctrace`（Instruments の CLI）、Python 3.10.13（pyenv）、uv、PyTorch 2.14.1
  - 確認できなかった: MLX の import は NSException で異常終了し、`torch.backends.mps.is_available()` は False だった。サンドボックスが Metal デバイスへのアクセスを止めている可能性が高い（未検証）。学習者が `!` でサンドボックス外から確かめる
- 演習の進め方（AI トラックの指示では、学習の中心となる TODO は学習者が実装する）。このリポジトリでの選択（`AGENTS.md` §2）と違うため、AI トラックの開始時にどちらに従うかを学習者に確認する。
