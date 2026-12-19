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

## 8. 実際のソフトウェアの実装と脆弱性を読む課題（計画、2026-12-19）

学習者の指示で加えた計画。2026-12-19 に学習者の指示で、必修の読解を v00 から始めた（作った課題は `projects/README.md` の一覧）。決定の理由は `docs/adr/0003-oss-and-vulnerability-reading.md`、課題の一覧と学習の順番は `projects/README.md`。既存の §1〜§7 と、完了済みの課題は変えない。

### 8.1 全体像

| 系列 | 内容 | 数 | 置き場所（作るとき） |
|---|---|---|---|
| r01〜r51 | 実物の読解（read）。製品ごとではなく、共通の技術でまとめる | 51 | `projects/rNN-名前/` |
| v00〜v12 | 脆弱性の解析（vulnerability）。脆弱性の種類でまとめ、候補の CVE を割り当てる | 13 | `projects/vNN-名前/` |

| 区分 | 優先度 | 課題 | 扱い |
|---|---|---|---|
| 必修 | S | r01〜r07、v00〜v12 | 推奨の順番（8.5）で進める |
| 発展（優先） | A | r08〜r18 | S の後、関心と必要に応じて選ぶ |
| 発展（応用） | B | r19〜r40 | 実用のアプリ・言語・道具。必要なときに |
| 任意 | C | r41〜r51 | 専門の領域。計画から外さずに残す |

**原則**

- 自作の課題（p 系列）は置き換えない。実物の読解は、その後に足す。
- p 課題の「実物を読む」の節で、もう読んだ箇所は再掲せず、参照する。読んだ例: p25 の libuv `threadpool.c`、p26 の Redis `ae.c`、p11 の runc `pivotRoot`、p12 の nginx `ngx_http_parse.c`、p29 の Linux `tcp_input.c`、p46 の PostgreSQL `proc.c`、p27 の Go `chansend`・`gopark`。
- 製品の実装が非公開の場合（Zoom・Slack・Discord・Figma・Google Docs・WhatsApp・1Password など）は、次の 3 つを分けて書く。
  - 公式の技術文献で確かめた事実【公式】
  - 似た OSS の実装【類似 OSS】
  - 推測【推測】
  - 非公開の製品の内部を、似た OSS の実装と混同しない。

### 8.2 課題の一覧

難易度: ★1（入口から 1 つの経路を辿る）〜★5（複数のサブシステムと最適化をまたぐ）。時間: 1 つの課題の教材を読み、説明できるようになるまでの粗い見積もり。

**必修（S）: 実物の読解**

| ID | 課題名 | 対象 | 難 | 時間 | 前提 | 関連する既存の課題 |
|---|---|---|---|---|---|---|
| r01 | Linux カーネルの処理経路 | Linux | ★4 | 25h | p17〜p24、p26 | p17〜p24（xv6）、p29（tcp_input）、p24（page_alloc）、p15 |
| r02 | コンテナの実行の連鎖 | Docker Engine、containerd、runc | ★3 | 15h | r01、p11、p23 | p11（自作のコンテナ）、p23（PID 1）、p47 |
| r03 | Go のランタイム | Go runtime | ★4 | 20h | p27、p25、r01 | p27、p25、p10 |
| r04 | libuv と Node.js | Node.js、libuv | ★3 | 15h | p26、p25、r01 | p26、p25 |
| r05 | V8 | V8 | ★5 | 25h | r04、p06（p42 を推奨） | p06（malloc）、p42（任意の VM） |
| r06 | Git の内部 | Git（Gitea の転送の部分を含む） | ★3 | 15h | p44、p30 | p44、p30、p04 |
| r07 | PostgreSQL の内部 | PostgreSQL | ★4 | 20h | p30〜p32、p46 | p30〜p32、p46、p33（保留） |

**必修（S）: 脆弱性の解析**

| ID | 課題名 | 種類 | 候補（教材を作るときに公式で確かめる） | 難 | 時間 | 前提 |
|---|---|---|---|---|---|---|
| v00 | 脆弱性の解析の進め方 | （全体の手順） | GitHub Security Advisories、各 OSS のセキュリティ情報、CNA | ★2 | 4h | p43 |
| v01 | 空間のメモリの安全 | Buffer Overflow、OOB Read/Write | OpenSSL CVE-2014-0160（Heartbleed）、curl CVE-2023-38545（SOCKS5 のヒープあふれ） | ★3 | 8h | v00、p04、p43、r09 は推奨 |
| v02 | 時間のメモリの安全 | Use-after-free、Double Free | V8・Chromium の UAF、Redis の Lua の UAF【要調査: 番号】 | ★4 | 8h | v00、r05、p06 |
| v03 | 整数の誤り | Integer Overflow、Truncation | Git CVE-2022-41903【要確認】ほか | ★3 | 6h | v00、r06、00 |
| v04 | 競合と TOCTOU | Race、TOCTOU、Symlink | Linux CVE-2016-5195（Dirty COW）、Docker CVE-2018-15664（docker cp）、runc CVE-2019-5736・CVE-2024-21626 | ★4 | 10h | r01、r02、p20 |
| v05 | パスとファイル | Path Traversal、Symlink | Git CVE-2024-32002【要確認】、node-tar のパスの検査【要調査: 番号】、Vite の server.fs の迂回【要調査: 番号】 | ★3 | 6h | r06、r04 |
| v06 | プロトコルの解釈のずれ | HTTP Request Smuggling、TLS・証明書の検証 | Node.js（llhttp）の smuggling のアドバイザリ【要調査】、curl・OpenSSL の証明書の検証【要調査】 | ★4 | 8h | p12、p29、r04 |
| v07 | 資源の枯渇・DoS・リーク | DoS、メモリリーク | HTTP/2 Rapid Reset CVE-2023-44487（nginx・Node.js・Go に影響）、Node.js の DoS のアドバイザリ【要調査】 | ★3 | 6h | p12、r04 |
| v08 | JavaScript の生態系 | Prototype Pollution、安全でないデシリアライズ、認可の迂回 | Next.js CVE-2025-29927（middleware の迂回）【要確認】、npm の汚染の事例【要調査】、PHP の unserialize【要調査】 | ★3 | 8h | r05、v00 |
| v09 | カーネルとサンドボックスの脱出 | Sandbox Escape | Linux CVE-2022-0847（Dirty Pipe）、Chromium のサンドボックスの脱出【要調査】 | ★5 | 8h | r01、r02 |
| v10 | サプライチェーン | Supply Chain Attack | xz CVE-2024-3094、npm・pnpm の事例【要調査】 | ★3 | 6h | r06、r14 を推奨 |
| v11 | DB とミドルウェア | 認証・認可、メモリ | PostgreSQL CVE-2025-1094【要確認】、Redis の最近のアドバイザリ【要調査】 | ★4 | 6h | r07、r11 を推奨 |
| v12 | 最近の脆弱性の追跡（続ける） | 全種類 | 3 か月ごとに、優先の OSS の公開から 12 か月以内の修正済みの脆弱性を 1〜2 件選ぶ | ★3 | 1 回 2h | v00 |

**発展（優先、A）**

| ID | 課題名 | 対象 | 難 | 時間 | 前提 | 関連する既存の課題 |
|---|---|---|---|---|---|---|
| r08 | Web サーバーと逆プロキシ | NGINX、Caddy | ★3 | 12h | p12、p26 | p12、p26 |
| r09 | HTTP クライアント | curl（libcurl） | ★3 | 10h | p29、p12 | p12、p16 |
| r10 | TLS と SSH | OpenSSL、OpenSSH | ★4 | 18h | p29、r01 | p29、09 |
| r11 | Redis | Redis | ★3 | 12h | p26、p20、p30 | p26（ae）、p20（COW）、p30 |
| r12 | etcd の保存と監視 | etcd（bbolt・watch） | ★3 | 10h | p36、p37、p31、p32 | p36（etcd の raft）、p31（bbolt） |
| r13 | Kubernetes の制御 | Kubernetes | ★4 | 15h | r02、r12、p47 | p47、p11 |
| r14 | パッケージマネージャーと依存の解決 | npm、pnpm、uv、pip、Cargo | ★3 | 12h | r04、r06 | p45、p44 |
| r15 | TypeScript のコンパイラ | TypeScript | ★4 | 15h | r05（p42 を推奨） | p42（任意） |
| r16 | Web のビルドとフレームワーク | Vite、esbuild、SWC、Next.js | ★4 | 15h | r15、r04 | p45 |
| r17 | リアルタイムの通信 | WebRTC（Jitsi・Jami。Zoom・Meet・Teams・Discord の公式文献） | ★4 | 18h | p29、p13、p16 | p29、p13、p16 |
| r18 | ブラウザの構造 | Chromium（Firefox・WebKit と比べる） | ★5 | 25h | r05、r01、p11 | p11（サンドボックス）、p26 |

**発展（応用、B）**

| ID | 課題名 | 対象 | 難 | 時間 | 前提 | 関連する既存の課題 |
|---|---|---|---|---|---|---|
| r19 | SQLite | SQLite | ★3 | 12h | p31、p30（p42 を推奨） | p31、p30、p42 |
| r20 | メッセージのブローカー | Kafka、RabbitMQ | ★3 | 12h | p30、p36 | p30、p36 |
| r21 | 時系列の DB | Prometheus | ★3 | 10h | p30、p38 | p38 |
| r22 | ほかの JS のランタイム | Bun、Deno | ★3 | 8h | r04、r05 | p26 |
| r23 | CPython | CPython | ★3 | 12h | p42、p06 | p42、p06 |
| r24 | PHP | PHP（Zend Engine） | ★3 | 10h | p42、p06 | p42 |
| r25 | JVM | OpenJDK（HotSpot） | ★4 | 15h | r05 | p06 |
| r26 | Rust のコンパイラと標準ライブラリ | rustc、std | ★4 | 15h | p28、p42 | p28、p30〜p32（Rust） |
| r27 | コンパイラの基盤 | LLVM | ★4 | 15h | r26 か r15 | p45 |
| r28 | ビルドの道具 | Make、CMake、Ninja | ★2 | 8h | p45 | p45 |
| r29 | デバッガ | GDB、LLDB | ★3 | 10h | p15、p43 | p15、p43、p19 |
| r30 | エディターと言語サーバー | VS Code（LSP）、Neovim、Zed | ★3 | 12h | r04 | p26 |
| r31 | 映像と音声の処理 | FFmpeg、mpv | ★4 | 12h | p25、r01 | p25 |
| r32 | 動画の配信 | PeerTube、Jellyfin、Navidrome（YouTube・Netflix・Spotify の公式文献） | ★3 | 10h | r31、r08 | p12 |
| r33 | ファイルの同期 | Syncthing、Nextcloud、Dolphin（KIO・inotify）（Dropbox・Google Drive の公式文献） | ★3 | 12h | r06、p34 | p34、p21 |
| r34 | 共同編集 | Yjs、ONLYOFFICE、Excalidraw、Penpot（Google Docs・Figma・Miro の公式文献） | ★4 | 15h | p34、r12 | p32（版） |
| r35 | チャット | Mattermost、Zulip（Slack・Discord の公式文献） | ★3 | 10h | r08、r11 | p12、p26 |
| r36 | 端から端までの暗号のメッセージ | Signal（libsignal）、Telegram（LINE・WhatsApp の公式文献） | ★4 | 12h | r10 | 09 |
| r37 | 全文検索 | Meilisearch（Google 検索は公式の論文） | ★3 | 12h | p31、01 | p31 |
| r38 | パスワードの管理 | Bitwarden、KeePassXC（1Password の公式文献） | ★3 | 10h | r10 | 09 |
| r39 | プロトコルの解析 | Wireshark | ★3 | 10h | p13 | p13、p40 |
| r40 | 誤りの収集 | Sentry | ★3 | 8h | p38 | p38、p39 |

**任意（C）**

| ID | 課題名 | 対象 | 難 | 時間 | 前提 | 関連する既存の課題 |
|---|---|---|---|---|---|---|
| r41 | 端末と監視 | Alacritty、htop | ★2 | 6h | p09、p43 | p09、p43 |
| r42 | 配信と音声の編集 | OBS Studio、Audacity | ★3 | 10h | r31 | — |
| r43 | 圧縮 | 7-Zip（LZMA）、zlib、zstd | ★3 | 8h | r06 | p04 |
| r44 | P2P のファイル共有 | libtorrent、qBittorrent | ★3 | 8h | p29 | p29 |
| r45 | PDF の描画 | MuPDF、SumatraPDF | ★3 | 8h | p13 | p13 |
| r46 | 画像の編集と 3D・CAD | Krita、Blender、FreeCAD | ★4 | 15h | r31 | p14（任意） |
| r47 | 地図と経路 | Organic Maps、OSRM（Google Maps の公式文献） | ★3 | 10h | 01 | p31 |
| r48 | 写真の管理 | Immich、Ente（Google Photos の公式文献） | ★2 | 6h | r07 | p46 |
| r49 | 表計算とプレゼン | LibreOffice Calc・Impress、ONLYOFFICE（Excel・Sheets・Slides・PowerPoint の公式文献） | ★3 | 10h | r34 | — |
| r50 | メールとカレンダー | Thunderbird、カレンダーの OSS【要選定】（Gmail・Outlook・Google Calendar の公式文献） | ★2 | 8h | p12 | — |
| r51 | 業務のデータのアプリ | Baserow、Odoo、Plane、Outline、Joplin、Actual Budget、Gitea（Airtable・Salesforce・Jira・Linear・Notion・Confluence・GitHub の公式文献） | ★2 | 12h | r07、r34 | p46 |

### 8.3 各課題の詳細

各課題の項目のうち、一覧（8.2）にない「学習の目的・学ぶ機能・技術の要素・成果物・完了の条件」を書く。共通の成果物と完了の条件は 8.7・8.8 にまとめ、ここには課題に固有のものだけを書く。

**参照する文献**:

- 各 OSS の公式のリポジトリ、公式の文書、RFC を使う（8.10）。
- 版（タグかコミットのハッシュ）は、教材を作るときに決めて記録する。
- 下の「入口」のファイル・関数の名前は、計画の時点の知識による【要確認】。教材を作るときに、決めた版で確かめる。

#### 必修（S）

- **r01 Linux カーネルの処理経路**
  - 目的: xv6 で学んだ仕組みが、実際のカーネルでどう大きくなっているかを辿る。
  - 機能: `read(2)` がページキャッシュに当たる・外れる場合、`epoll_wait`、`fork` と COW、ページフォルト、スケジューラ（EEVDF）。
  - 要素: システムコールの入口、VFS、ページキャッシュ（folio）、ブロック層、epoll の待ち行列、ランキュー。
  - 入口の例: `fs/read_write.c`、`mm/filemap.c`、`fs/eventpoll.c`、`kernel/fork.c`、`kernel/sched/fair.c`【要確認】。
  - 成果物: 4 つの経路の呼び出しの図と、xv6 との対応表。
  - 完了: 4 つの経路を、ファイル・関数・行の単位で、決めた版に対応づけて説明する。
- **r02 コンテナの実行の連鎖**
  - 目的: `docker run` から、プロセスが namespace の中で動き出すまでを辿る。
  - 機能: dockerd から containerd への gRPC、shim、runc の create・start、overlayfs、cgroups v2、seccomp。
  - 要素: OCI の runtime spec、プロセスを分けて親子をつなぐ仕組み、`/proc/self/fd` の扱い。
  - 成果物: プロセスの親子と、fd の受け渡しの図。p11 の自作との差の表。
  - 完了: 各段で、どの部品が何のシステムコールを呼ぶかを示す。
- **r03 Go のランタイム**
  - 目的: goroutine・チャネル・GC が、OS のスレッドとメモリの上でどう動くかを理解する。
  - 機能: GMP のスケジューラ（盗み・preemption）、netpoller、GC（並行の mark、write barrier、pacer）、map（SwissTable）、チャネル。
  - 入口の例: `runtime/proc.go`、`runtime/netpoll_epoll.go`、`runtime/mgc.go`、`internal/runtime/maps`【要確認: 1.27 での位置】。
  - 成果物: G・M・P の状態の遷移の図、GC の段階の図。
  - 完了: `go f()` から、別のスレッドで f が動くまでを説明する。
- **r04 libuv と Node.js**
  - 目的: JS の `fs.readFile`・`http.createServer` から、epoll と thread pool までを辿る。
  - 機能: イベントループの段（timers・poll・check）、thread pool への仕事の投入、`process.nextTick` とマイクロタスク、ストリームの背圧。
  - 要素: C++ のバインディング（`src/node_*.cc`）、`uv_run`。
  - 成果物: 1 周の図と、p26 の自作のループとの差の表。
  - 完了: 2 つの API の経路を、JS → C++ → libuv → システムコールの順に示す。
- **r05 V8**
  - 目的: JS がバイトコードと機械語になり、オブジェクトがメモリに置かれる仕組みを理解する。
  - 機能: パーサ、Ignition（バイトコード）、Sparkplug・Maglev・TurboFan の層【要確認: 今の層】、隠れクラス（Map）とインラインキャッシュ、最適化をやめる処理（deopt）、Orinoco の GC（若い世代の Scavenger、古い世代の mark-compact）。
  - 成果物: 1 つの関数が層を上がる図、オブジェクトの配置の図。
  - 完了: `--print-bytecode` などの公式の観測の手段で、教材の説明を 1 つ確かめる手順を示す（実行は任意）。
- **r06 Git の内部**
  - 目的: 内容でアドレスを決める保存、圧縮、差分、合流の仕組みを理解する。
  - 機能: オブジェクト（blob・tree・commit、zlib、SHA-1・SHA-256）、packfile と delta、index、merge-ort、ref、smart HTTP と protocol v2（Gitea の受け取りの部分）。
  - 成果物: `git add`・`commit`・`push` の経路の図。
  - 完了: 3 つの命令について、書かれるファイルと呼ばれる関数を示す。
- **r07 PostgreSQL の内部**
  - 目的: p30〜p32・p46 で学んだものが、実際の DB でどう組み合わさるかを辿る。
  - 機能: 1 つの SELECT の parser → planner → executor、バッファマネージャー（clock-sweep）、ヒープのタプル（xmin・xmax）と可視性の判定、WAL とチェックポイント、VACUUM、錠（p46 の続き）。
  - 成果物: 経路の図、p31・p32 の自作との対応表。
  - 完了: 1 つの UPDATE が、ページ・WAL・可視性に何を残すかを説明する。
- **v00〜v12**
  - 共通の成果物と完了の条件は 8.8。
  - 各課題で、候補から 2〜3 件を選ぶ。そのうち 1 件以上は、教材を作る時点で公開から 12 か月以内のものにする（修正のコミットが公開済みのもの）。
  - 各件で、次の 4 つを示す。
    - 修正の前のコードが、何を前提にしていたか
    - その前提がどこで崩れたか
    - 修正が何を足したか
    - 回帰テストが何を確かめるか

#### 発展（A）

- **r08**: NGINX の master・worker の process、イベントのモジュール、upstream と keepalive。Caddy の Go のサーバーと、ACME で証明書を自動で取る仕組み。
- **r09**: libcurl の easy と multi の interface、接続の再利用、HTTP/2・HTTP/3 の層、TLS の層を差し替える仕組み。
- **r10**: OpenSSL の TLS 1.3 のハンドシェイクの状態機械、record 層、X.509 の検証。OpenSSH の権限の分離と sandbox。暗号の自作はしない（`AGENTS.md` §7）。
- **r11**: Redis の dict の少しずつの rehash、listpack・skiplist、RDB（fork と COW）、AOF の fsync、複製。
- **r12**: etcd の MVCC（revision）と bbolt、watch の配信、lease。p36 の raft の続き。
- **r13**: Kubernetes の API サーバーと etcd の watch、informer と reconcile のループ、scheduler、kubelet から CRI、containerd。
- **r14**: npm・pnpm の node_modules の配置（pnpm は内容でアドレスを決める保存、hard link・symlink）、lockfile、uv の解決器（PubGrub）【要確認】、Cargo の依存の解決と semver。
- **r15**: TypeScript の scanner → parser → binder → checker → emitter、構造的な型、型の推論。Go への移植の状況【要確認】。
- **r16**: esbuild（Go、並列の解析）、SWC（Rust）、Vite（開発のときの ESM の配信と HMR、本番のバンドル）【要確認: 今のバンドラー】、Next.js（RSC、SSR、ルーティング、ビルド）。
- **r17**: ICE・STUN・TURN、DTLS-SRTP、RTP・RTCP、ジッターバッファ、輻輳の制御（GCC・transport-cc）、SFU（Jitsi Videobridge）。
- **r18**: Chromium の複数のプロセス（browser・renderer・GPU）、site isolation と sandbox、Mojo の IPC、Blink の描画の段（style → layout → paint → composite）、ネットワークのサービス。Firefox（Gecko）・WebKit の構造と比べる。

#### 発展（B）・任意（C）

8.2 の「対象」の列を、学ぶ機能の範囲とする。各課題では、製品を成り立たせている中心の技術を 1〜3 個に絞る。画面の再現や CRUD は扱わない。

| ID | 中心の技術 |
|---|---|
| r34 | CRDT（Yjs）と OT（ONLYOFFICE）の比較 |
| r33 | ブロックのハッシュと版のベクトルによる衝突の検出 |
| r37 | 転置インデックスと誤字に強い検索 |
| r47 | contraction hierarchies |
| r43 | LZMA の range coder |
| r44 | DHT（Kademlia）と rarest-first |
| r49 | 数式の依存のグラフと再計算 |
| r46 | Blender の依存のグラフ |

### 8.4 既存の課題との対応

| 既存の課題・モジュール | 続きの読解 | 続きの脆弱性の解析 |
|---|---|---|
| 00・p01・p04・p43（メモリ・バイト・調べる道具） | r05、r23〜r25 | v00、v01、v03 |
| p06（malloc） | r05、r23、r24 | v02 |
| p17〜p24（xv6） | r01 | v04、v09 |
| p11・p23（コンテナ・PID 1） | r02、r13 | v04、v09 |
| p25〜p27（並行・ループ・Go） | r03、r04、r22 | v07 |
| p28（C++） | r05、r18、r26 | v02 |
| p29・p12・p13・p16（ネットワーク） | r08、r09、r10、r17、r39 | v06、v07 |
| p30〜p32・p46（ストレージ・DB） | r07、r11、r12、r19、r20、r21 | v11 |
| p33（保留） | r07 が同じ概念を実物で扱う | — |
| p34〜p37（分散） | r12、r13、r20、r33、r34 | — |
| p38・p39（観測・障害） | r21、r40 | v12 |
| p40（ファジング） | r39 | v01〜v03（ファジングで見つかった事例を選ぶ） |
| p41（OSS の変更） | r 系列の全部（読む → 直す の土台） | v12 |
| p42（任意の VM） | r05、r15、r23〜r27 | — |
| p44・p45（git の履歴・ビルドとリンク） | r06、r14、r28 | v10 |

**依存の流れ**（学習者の指示の例と同じ形）:

- メモリの管理 → r05（V8）・r23（CPython） → v02（Use-after-free）
- OS → r01（Linux）・r02（Docker・runc） → v04・v09
- 並行処理 → r03（Go）・r04（libuv） → v04（競合）・v07
- ネットワーク → r08（NGINX）・r09（curl）・r17（WebRTC） → r35（Slack 型のチャット）・v06
- データ構造 → r06（Git）・r30（エディター）・r37（検索）
- DB → r07（PostgreSQL）・r19（SQLite）・r11（Redis） → v11
- 分散 → r12（etcd）・r13（Kubernetes）・r20（Kafka）・r34（共同編集）・r33（ファイルの同期）
- コンパイラ → p42 → r15（TypeScript）・r05（V8）・r27（LLVM）・r16（SWC）
- セキュリティ → r10（OpenSSL・OpenSSH） → r36・r38・v 系列

### 8.5 推奨の学習の順番

今の位置は 07（p34 完了、p35 の途中）。推奨（決めるのは学習者）:

```
  07 の途中      p35（途中）
  必修の読解 I   v00 → r01 → r02 → v04 → v09 → r03 → r04 → v07 → r05 → v02 → v01 → v03 → v08
                 → r06 → v05 → v10 → r07 → v11 → v06                     （約 230h。v12 は以後 3 か月ごと）
  07 の残り      p36 → p37 →（A）r12 → r13
  08・09・10     p38 → p39 → p40 → p41（既存の順番のまま）
  発展（A）      r08・r09・r10・r11・r14・r15・r16・r17・r18（前提を満たしたものから）
  発展（B）・任意（C） 関心に応じて
```

**順番の理由**

- **必修の読解を 07 の残り（Raft）より先に置く案**
  - r01〜r07 の前提（02〜05）は、全部終わっています。
  - 学習者の優先度 S が、この範囲です。
  - Raft（p36・p37）は、r12・r13 の前提なので、A の直前に置けば足ります。
- **p35 を先に終える**: 途中だからです。
- **v00 を最初に置く**: 一次情報の集め方と安全の規則を、ほかの v 課題の前提にするためです。
- **v 課題を、対応する r 課題の直後に置く**: 例えば r05（V8）の直後に v02（UAF）を置きます。読んだ実装の上で、脆弱性を読むためです。
- **v06 を最後に置く**: p12・p29・r04 を前提にするためです。

**別の案**: 07 を全部（p36・p37）終えてから、必修の読解に入る。分散の流れが途切れない利点があり、S に届くのが約 80 時間遅れる。

### 8.6 時間の見積もり

粗い見積もり（教材を読んで説明できるまで）。v12 は 1 年分（4 回）で数える。

| 区分 | 課題 | 時間 |
|---|---|---|
| 必修（読解） | r01〜r07 | 約 135h |
| 必修（脆弱性） | v00〜v12 | 約 90h |
| **追加の必修の合計** | | **約 225h** |
| 発展（A） | r08〜r18 | 約 160h |
| 発展（B） | r19〜r40 | 約 250h |
| 任意（C） | r41〜r51 | 約 100h |

| 範囲 | 時間 |
|---|---|
| 既存の計画（§2、モジュールの見積もり） | 約 700h |
| 既存 ＋ 追加の必修 | 約 925h |
| ＋ 発展（A） | 約 1,085h |
| ＋ 発展（B）・任意（C）の全部 | 約 1,435h |

過大にしないための調整:

- A 以降は、必修ではない。
- 製品ごとではなく技術ごとにまとめ、課題を約 60 個に抑えた。
- 各課題の範囲を「1 つの機能の入口から目的の処理まで」に絞る。

### 8.7 教材の共通の仕様: 実装の解析（r 系列）

各教材に、次を含める（学習者の指示の 18 項目）。

1. ソフトウェアの目的
2. 全体のアーキテクチャ
3. 使われている言語とその役割
4. 参照する OSS のリポジトリ
5. 参照した版（タグかコミットのハッシュ）
6. 対象のファイルのパス・関数・クラス
7. 入口から主な処理までの呼び出しの経路
8. 実際のコードに基づく、簡略化した実装か擬似コード（実際のコードとの対応を、ファイルと行で示す）
9. メモリの配置・データの流れ・処理の流れの図
10. データ構造とアルゴリズム
11. 時間と空間の計算量
12. OS・CPU・GPU・ネットワークとの関係
13. 並行・並列の仕組み
14. その実装が選ばれた理由
15. 性能・信頼性・セキュリティの上のトレードオフ
16. 外部のライブラリと自前の実装の境界
17. 既存の学習の課題との対応
18. 参考の文献・公式の文書

**書き方**

- ソースを大量に写さない。重要な処理を抜き出し、元のファイル・行と対応づけた教育用の実装か擬似コードにする。ライセンスの表示が要るものは、それに従う【要確認: 各 OSS のライセンス】。
- 記述の種類を示す（`AGENTS.md` §5 の【仕様】【環境】【観測】【簡略化】に、【公式】【類似 OSS】【推測】を加える）。

**コードの解説**: 文法ではなく、次の 9 つを説明する（学習者の指示の 5 章）。

- 処理が要る理由
- データ構造を選んだ理由
- メモリで起きること
- 関数とモジュールの関係
- OS・ハードウェアへの処理
- 別の実装の問題
- 不変条件・前提
- エラー処理の理由
- 脆弱性につながる誤り

各行のコメントと図は、`AGENTS.md` §5 に従う。

**ソースの取得**

- 大規模なものは、決めた版の必要なディレクトリだけを取得する（`git clone --depth 1 --filter=blob:none --sparse` と sparse-checkout）か、公式のソースの閲覧を使う。
- 取得の手順は、`scripts/fetch_oss.sh` に足す。
- ビルドは必須にしない。

### 8.8 教材の共通の仕様: 脆弱性の解析（v 系列）

各件に、次を含める（学習者の指示の 14 項目）。

1. CVE の番号と公式の情報
2. 報告日、影響する版、修正した版
3. 対象のリポジトリ
4. 原因のファイル・関数
5. 本来の正しい動作
6. 修正の前のコードの解説
7. 根本の原因
8. メモリ・データ・処理の状態の図
9. 修正のコミットと差分
10. 修正の後のコードの解説
11. 修正で問題が消える理由
12. 回帰テストの内容
13. 同じ種類を防ぐ設計・実装の方法
14. 既存の低レイヤーの学習との関係

**安全の規則**

- 攻撃用のコード（エクスプロイト）と、実際のサービスへの攻撃は書かない・行わない。
- 脆弱な版の実行は、必須にしない。必要なときは、ネットワークのない隔離したコンテナで、公開の回帰テストを動かす範囲に限る。
- ブラウザの自動操作は使わない（ホストの CLAUDE.md の封じ込めの方針）。

**選び方**

- 公式のアドバイザリと、公開の修正コミットの両方が確かめられるものだけを選ぶ。
- 各課題で、1 件以上は「教材を作る時点で、公開から 12 か月以内」のものにする。

### 8.9 既存の計画との差分

| 文書 | 変更 |
|---|---|
| `docs/CURRICULUM.md` | §8 を追加した。§1〜§7 は変えていない |
| `projects/README.md` | r・v 系列の一覧（状態「計画のみ」）と、推奨の順番の行を追加した。p 系列の行と状態は変えていない |
| `docs/adr/0003-oss-and-vulnerability-reading.md` | 新規（決定の記録） |
| `README.md` | ロードマップに 1 行を追加した |
| `PROGRESS.md`・完了済みの課題・実装のコード | 変えていない |

§4 の「意図的に範囲外」との関係:

- 検索エンジン・GUI のアプリ・WASM の一部（ブラウザの構造の中）は、読解の対象（発展・任意）に入れた。
- 自作の課題としては、引き続き範囲外にする。

### 8.10 未調査の事項と、今後に調べること

- **版と位置**: 各 OSS の、教材を作る時点の最新の安定版と、入口のファイル・関数の位置。8.3 の名前は計画の時点の知識による。
  - 特に要確認: Go 1.27 の map の実装の位置、V8 の今の JIT の層、Vite の今のバンドラー、TypeScript の Go への移植の状況、uv の解決器。
- **CVE の候補**: 8.2 で【要確認】【要調査】と書いたもの。公式のアドバイザリ、影響する版、修正のコミットを確かめる。確かめられないものは、教材にしない。
- **非公開の製品の公式の文献**: Zoom・Slack・Discord・Figma・Google Docs・Dropbox・WhatsApp・1Password・Google Maps・Google Photos。公式の技術ブログ・白書の有無と URL。見つからないものは、【類似 OSS】だけで扱い、その旨を書く。
- **OSS の選定**: カレンダーの OSS（r50）が未選定。Ente と Immich、Organic Maps の最新のリポジトリの位置も要確認。
- **ライセンス**: 各 OSS のライセンスと、教材での引用の範囲（短い引用と対応づけで足りるか）。
- **ソースの取得の現実性**: Chromium・Firefox・LibreOffice・Blender の部分的な取得の大きさと、公式のソース閲覧サイトの利用条件。
- **見積もりの見直し**: 時間は粗い見積もり。最初の 2〜3 個の教材を作った後に見直す。
