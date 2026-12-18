# カリキュラム

状態: 初期版（2026-12-17）。学習者の承認待ち。根拠の URL は `docs/SOURCES.md`、到達レベルの定義は `docs/SKILL_MATRIX.md`。

## 1. 方針

- 学習順序は、大学教材の前提関係、実務での使われ方、学習者の目的（AI が書いたコードを読める、障害を計測で直せる）の順に優先して決めた。roadmap.sh は漏れの確認だけに使った。
- 大学の課題が公開されていて元の言語で取り組めるものは、それを使う（6.1810・CS144・15-445・6.5840）。独自の演習は、公開課題がないところと、実務の調査演習（Investigate）に絞る。
- 自作（Build）は原理の理解に必要な最小限にとどめる。その後に必ず実際の実装を読む（Read）か、直す（Modify）。

### 言語の役割

| 言語 | 主に使う場面 |
|---|---|
| C | 00 のビット・ABI の観測、02 の xv6 とシステムコール、03 の epoll・libuv の読解 |
| C++ | 04 の CS144（C++23）、05 の BusTub（C++20）と RocksDB・LevelDB の読解、03 のメモリモデルの比較 |
| Rust | 00・01 のメモリ配置とデータ構造、05 のストレージ演習、06 のインタプリタ、03 の Tokio の読解 |
| Go | 01・03 のランタイム（map・GMP・GC）、04 の net/http、07 の 6.5840、08 のプロファイリング |

## 2. 学習順序と依存関係

```mermaid
flowchart LR
  M00[00 計算機システム] --> M01[01 データ構造とメモリ]
  M00 --> M02[02 OS]
  M01 --> M03[03 並行処理とランタイム]
  M02 --> M03
  M03 --> CPP[C++ ブリッジ]
  CPP --> M04[04 ネットワーク]
  CPP --> M05[05 ストレージと DB]
  M04 --> M07[07 分散システム]
  M05 --> M07
  M07 --> M08[08 性能と信頼性]
  M08 --> M10[10 OSS 開発]
  M05 -.任意.-> M06[06 コンパイラと VM]
  M09[09 セキュリティと正しさ<br/>全モジュールで横断]
```

| 順 | モジュール | 分類 | 目標 | 概算時間 | 演習方式 |
|---|---|---|---|---|---|
| 1 | 00 computer_systems | 必須 | 2〜4 | 40h | Build・Read・Investigate |
| 2 | 01 data_structures_and_memory | 必須 | 3〜4 | 45h | Build・Read・Modify |
| 3 | 02 operating_systems | 必須 | 2〜4 | 90h | Build（xv6 lab）・Read・Investigate |
| 4 | 03 concurrency_and_runtime | 必須 | 3〜4 | 60h | Build・Read・Investigate |
| 5 | cpp_bridge | 必須 | 3 | 15h | Build（BusTub P0）・Read |
| 6 | 04 networking | 必須 | 3〜4 | 80h | Build（CS144）・Read・Investigate |
| 7 | 05 storage_and_database | 必須 | 3 | 90h | Build（BusTub P1〜P4）・Read・Investigate |
| 8 | 07 distributed_systems | 必須 | 3〜5 | 100h | Build（6.5840 Lab 1〜4）・Read・Investigate |
| 9 | 08 performance_and_reliability | 必須 | 4 | 45h | Investigate・Modify |
| — | 09 security_and_correctness | 必須（横断） | 3 | 各モジュールに 2〜5h ＋ 独立 20h | Investigate・Modify |
| 10 | 10 oss_engineering | 専門 | 4 | 60h〜 | Read・Modify |
| 任意 | 06 compiler_and_vm | 発展 | 2 | 50h | Build・Read |

概算時間は、講義の課題量からの粗い見積もり（合計 約 700h）。各モジュールの開始時に見直す。

**順序の理由**
- 00 を最初に置く: 以降のすべてで「メモリ上にどう並ぶか」「どの命令になるか」を前提にするため（15-213 が OS・ネットワークの前提科目である構成に合わせた）。
- 02 と 03 の後に C++ ブリッジを置く: C でポインタと ABI、Rust で所有権を学んだ後なら、C++ は「C に何を足したか」「Rust がそれをどう制約したか」の比較で短く学べる。C++ を最初に使う CS144 と BusTub の直前に置く。
- 04・05 を 07 の前に置く: 分散システムの障害（タイムアウト・部分障害・永続化）は、単一ノードのネットワークとストレージの挙動を理解していないと説明できないため。6.5840 の前提科目（6.1810 など）とも一致する。
- 08 は 07 の後: それまでのモジュールで作ったもの・読んだものを題材に、計測と障害調査を行うため。
- 06 は任意: バックエンド・インフラ・SRE との関連が他より弱い。.NET の PGO や Go コンパイラの最適化を読むときに戻る。

## 3. 各モジュールの対応表

凡例: 大学＝対応する講義と課題、実務＝企業の公開事例、OSS＝読解・改修の対象、Web＝普段の Web 開発との関係。

### 00 computer_systems（必須）

| 観点 | 内容 |
|---|---|
| 原理 | 整数・浮動小数点の表現、エンディアン、文字エンコーディング（UTF-8）、レジスタとアセンブリ、スタックフレームと呼び出し規約、アラインメント、CPU キャッシュと局所性、コンパイル・リンク、ELF と ABI、name mangling と vtable、FFI（cgo・Rust の `extern "C"`）、デバッガ（gdb / lldb） |
| 大学 | CMU 15-213（datalab, bomblab, cachelab）、CS:APP 2〜3, 5〜7 章 |
| 実務 | Meta BOLT（コード配置による性能改善）、Apple の x86_64 / arm64 の差 |
| OSS | Go `internal/abi`、Rust の型レイアウト（`std::mem`）、Go と Rust のコンパイラ出力 |
| Web | JSON・バイナリプロトコルのエンコード、構造体のパディングによるメモリ増、Apple Silicon と x86 のイメージの違い |
| 前提 | なし |
| 注意 | Bomb / Attack Lab の配布バイナリは x86-64。arm64 の Docker では直接動かないため、独自のアセンブリ読解演習に置き換えるかを 00 の開始時に決める |

### 01 data_structures_and_memory（必須）

| 観点 | 内容 |
|---|---|
| 原理 | 計算量、動的配列、連結リスト、スタック・キュー・リングバッファ、ハッシュテーブル（開番地法・SwissTable）、木（平衡木・B-tree・トライ）、スキップリスト、ヒープ、グラフ探索（BFS・DFS・Dijkstra）、ソートと二分探索、メモリアロケーションとアリーナ、所有権・ライフタイム（Rust）と RAII（C++）、キャッシュ局所性 |
| 大学 | MIT 6.006（OCW Spring 2020。課題は Python なので演習は独自に設計）、CS:APP 9 章（malloc） |
| 実務 | Google SwissTable、Meta F14、Google TCMalloc Temeraire |
| OSS | Go `runtime/slice.go`・`internal/runtime/maps`（Go 1.24 以降の SwissTable 実装。ファイル位置は 1.27.5 で要確認）、Rust `Vec`・`hashbrown` |
| Web | slice の再割り当て、map の反復順、JSON デコード時のアロケーション、LRU キャッシュ |
| 前提 | 00 |

### 02 operating_systems（必須）

| 観点 | 内容 |
|---|---|
| 原理 | ユーザーモードとカーネルモード、割り込みとトラップ、システムコール、プロセスとスレッド、fork / exec、スケジューリング、仮想メモリとページング、ファイルディスクリプタ、シグナル、IPC、ファイルシステム（inode・マウント）、namespace・cgroups・コンテナ（OCI の rootfs）、systemd とプロセス監視、ulimit |
| 大学 | MIT 6.1810（xv6 の util, syscall, pgtbl, traps, cow, lock, fs, mmap）、OSTEP、CS:APP 8 章（tshlab） |
| 実務 | Google Borg、AWS Firecracker、Google gVisor |
| OSS | xv6-riscv、Linux（`fs/`・`kernel/` の該当箇所）、runc |
| Web | Docker の隔離の仕組み、fd 枯渇（too many open files）、シグナルとグレースフルシャットダウン |
| 前提 | 00 |

### 03 concurrency_and_runtime（必須）

| 観点 | 内容 |
|---|---|
| 原理 | OS スレッド、Mutex・セマフォ・Atomic、メモリモデル（C++ / Rust / Go）、デッドロック、goroutine と GMP、チャネル、イベントループと非同期 I/O（epoll・libuv・Tokio）、GC と escape analysis、キャンセル・タイムアウト（`context`）、Backpressure |
| 大学 | MIT 6.1810（lock lab）、OSTEP の並行処理編 |
| 実務 | Go GC の経緯と GC ガイド、.NET 10 GC（DATAS） |
| OSS | Go `runtime/proc.go`・`runtime/netpoll_epoll.go`、libuv、Tokio |
| Web | Node.js のイベントループと Promise、goroutine リーク、DB コネクションプールの待ち |
| 前提 | 01・02 |

### cpp_bridge（必須・短期）

| 観点 | 内容 |
|---|---|
| 原理 | RAII とデストラクタ、ムーブセマンティクス、Rule of 0/3/5、`unique_ptr` / `shared_ptr`、STL コンテナ、テンプレートの基礎、例外と未定義動作、CMake |
| 大学 | CMU 15-445 P0（C++ Primer）、CS144 checkpoint 0 |
| OSS | BusTub、CS144 Imp |
| 範囲外 | テンプレートメタプログラミング、コルーチン、モジュール |
| 前提 | 00〜03（特に C のポインタと Rust の所有権） |

### 04 networking（必須）

| 観点 | 内容 |
|---|---|
| 原理 | OSI と TCP/IP の層、IP ルーティング・ARP・サブネット、UDP・TCP（再送・フロー制御・輻輳制御）、DNS、ソケット、I/O 多重化、HTTP/1.1・Keep-Alive・HTTP/2（gRPC の前提）、WebSocket・SSE、シリアライズ（JSON・protobuf）、TLS の原理、netfilter、パケットキャプチャ（tcpdump・ss） |
| 大学 | Stanford CS144（checkpoint 0〜7、C++23） |
| 実務 | Google Maglev、BBR、Meta Katran |
| OSS | Go `net/http`・`net` の poller、CS144 Imp |
| Web | タイムアウト設定、Keep-Alive とコネクションプール、リバースプロキシ、HTTP/2 の多重化 |
| 前提 | 03、cpp_bridge |
| 制限 | 暗号・TLS を本番利用目的で自作しない |

### 05 storage_and_database（必須）

| 観点 | 内容 |
|---|---|
| 原理 | ディスク I/O、ページキャッシュ、fsync、バッファプール、B+Tree、LSM-Tree、インデックス、クエリ実行、トランザクションと分離レベル（異常の種類）、ロック、MVCC、WAL とクラッシュリカバリ、キャッシュ層（Redis 型）、スキーマ移行と N+1 |
| 大学 | CMU 15-445（BusTub P1〜P4、C++20） |
| 実務 | AWS DynamoDB、S3 ShardStore、Aurora、Meta MyRocks |
| OSS | BusTub、SQLite、LevelDB・RocksDB |
| Web | インデックス設計と SQL の実行計画、分離レベルとロスト更新、DB の耐久性設定 |
| 前提 | 01・02、cpp_bridge |
| 注意 | P1・P2 はコーディングエージェントの使用禁止（`AGENTS.md` §3） |

### 07 distributed_systems（必須）

| 観点 | 内容 |
|---|---|
| 原理 | 部分障害、タイムアウト・リトライ・ジッター、冪等性、一貫性（線形化可能性・CAP）、レプリケーション、パーティショニング、論理時計、分散合意と Raft、メッセージング（ログ型ブローカー）、ロードバランシング、サーキットブレーカー・レート制限・負荷制限 |
| 大学 | MIT 6.5840（Lab 1 MapReduce、Lab 2 KV server、Lab 3 Raft、Lab 4 KV Raft。Lab 5 は任意） |
| 実務 | AWS Builders' Library（タイムアウトとリトライ、冪等 API）、Google Spanner、Chubby |
| OSS | etcd の raft 実装 |
| Web | 注文・決済の冪等キー、リトライの増幅、クラウドの一貫性モデル |
| 前提 | 03・04・05 |
| 環境 | Docker Compose で複数ノードを立て、`tc netem` で遅延・損失を注入する |

### 08 performance_and_reliability（必須）

| 観点 | 内容 |
|---|---|
| 原理 | 可観測性（ログ・メトリクス・トレース）、CPU・メモリのプロファイリング、レイテンシ分布、負荷試験、キャパシティ（load average・確率の基礎）、グレースフルシャットダウン、障害注入、SLI・SLO、根本原因分析、性能劣化コミットの特定（`git bisect`） |
| 実務 | Google SRE Book（SLO）、AWS Builders' Library（負荷制限）、Google-Wide Profiling |
| OSS | 01〜07 で扱った自作・既存コード |
| Web | p99 の悪化調査、メモリリーク、インシデントレポート |
| 前提 | 07 |

### 09 security_and_correctness（必須・横断）

| 観点 | 内容 |
|---|---|
| 原理 | メモリ安全性と未定義動作、Sanitizer、Fuzzing、Property-based testing、不変条件、エラー伝播の契約（Go の error・Rust の Result・C++ の例外）、入力検証、権限、暗号の基本要素（ハッシュ・共通鍵・公開鍵・パスワードハッシュ）、認証・認可（セッション・JWT・OAuth/OIDC）の原理、OWASP Top 10 |
| 実務 | Android の Rust 移行、Microsoft の CVE 分析、OSS-Fuzz |
| 進め方 | 各モジュールのレビューで扱う。独立した演習は 05 の後に Fuzzing と既存モジュールの安全性改善を行う |

### 10 oss_engineering（専門）

| 観点 | 内容 |
|---|---|
| 原理 | 未知のリポジトリの構成把握、ビルドとテスト、処理経路の追跡、Issue・PR からの背景理解、変更、計測、PR 本文と設計判断の説明、レビュー対応 |
| 実務 | Go Contribution Guide、rustc-dev-guide |
| OSS 候補 | Go 標準ライブラリ・runtime、Rust std、Tokio、Redis、SQLite、RocksDB、etcd、Envoy、Linux |
| 制限 | 外部への PR 提出は学習者の承認が必要 |

### 06 compiler_and_vm（発展・任意）

| 観点 | 内容 |
|---|---|
| 原理 | 字句解析、構文解析、AST、型検査、インタプリタ、バイトコードとスタック型 VM、最適化（定数畳み込み・インライン化・PGO） |
| 大学 | Stanford CS143（Cool コンパイラ、C++。課題コードの入手可否は未確認のため独自演習を設計） |
| 実務 | .NET 9 の性能改善、Bing の Dynamic PGO |
| 言語 | Rust |

## 4. 網羅性の確認（roadmap.sh）

確認したロードマップ: Computer Science、Linux、Go、Rust、Backend、C++（2026-12-17）。漏れていた項目を上の対応表に追加した。

| 追加した項目 | 追加先 |
|---|---|
| ソート・探索・グラフ探索・トライ・スキップリスト | 01 |
| 文字エンコーディング、デバッガ、FFI、vtable | 00 |
| 割り込み、コンテナランタイム、systemd、ulimit | 02 |
| L2/L3（ARP・ルーティング）、netfilter、パケット解析、HTTP/2、WebSocket・SSE、シリアライズ | 04 |
| クエリ実行、分離レベル、キャッシュ層、スキーマ移行・N+1 | 05 |
| ロードバランシング、サーキットブレーカー、レート制限 | 07 |
| 確率の基礎、`git bisect` | 08 |
| 暗号の基本要素、認証・認可、OWASP、エラー処理の契約 | 09 |

意図的に範囲外とした項目と理由:
- 計算複雑性（NP 完全）、デザインパターン、UML: システム開発での効果が小さい
- Kubernetes、マイクロサービス、サーバーレス、サービスメッシュ: 特定基盤の使い方で、原理は 02・07 で扱う
- 検索エンジン、NoSQL の各種類、ORM: 05 の B+Tree・LSM の基礎の応用として必要時に扱う
- テンプレートメタプログラミング、Rust のマクロと variance、リフレクション: 言語の深掘りで、目的への寄与が小さい
- WASM、組み込み、GUI、ゲーム、LLM 統合: 対象職種から外れる

## 5. projects/: 仕様から自分で実装する課題

2026-12-18 に学習者の指示で追加。42 のカリキュラムを参考に、モジュールで学んだ原理を「仕様だけを手がかりに自分で設計・実装する」課題として `projects/` に置く。モジュールと大学の課題は置き換えない。

- 対応表・分類（既存・拡張・新規・対象外）・資料の信頼度: `docs/42_MAPPING.md`
- 課題の一覧・進め方・テストの実行: `projects/README.md`
- 進め方の違い: `projects/` だけは解答をエージェントが書かない（`AGENTS.md` §2）

| 前提のモジュール | 取り組める課題 |
|---|---|
| 00・01 | p01-libft → p02-ft_printf → p03-get_next_line → p04-hexdump、p05-push_swap、p06-malloc |
| 02-1 | p07-pipex |
| 02 のシグナル（02-8） | p08-minitalk、p09-minishell |
| 02 の後半 | p11-container、p15-strace |
| 03 | p10-philosophers |
| 04 | p12-webserv、p13-packet_parser、p16-ping |
| 任意 | p14-raytracer |


## 6. projects への移行（2026-12-18）

学習者の指示で、02-2 以降のモジュールの内容は、`projects/` の課題（p17〜p42）として進める。学習者は、仕様・前提の資料・各行のコメント付きの解答を読む形のほうが理解しやすいため。モジュールと課題の対応、公開の条件、学習の順番は `projects/README.md` の「元のカリキュラムとの接続」。上の §2・§3 の順序と対応表（何を学ぶか）は変えない。

## 7. 外部の評価を受けた変更（2026-12-18）

GPT による評価を受けて、記述の種類の区別、調べる道具・ビルドとリンク・git の履歴・DB の運用の課題（p43〜p47）、各課題での観測の実演と OSS の読解、課題の重点の絞り込みを加えた。学習者が自分で手を動かす案は保留した。採否と理由は `docs/adr/0002-curriculum-review.md`。
