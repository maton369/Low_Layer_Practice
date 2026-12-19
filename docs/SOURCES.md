# 参照情報

調査日: 2026-12-17。公式サイトを読み取り専用で取得して確認した。
「未確認」は、ページを取得できなかった、記載がなかった、または調べていない項目。
企業の項目は公開文書の記述だけを根拠とし、社内の事情や全社員の学習内容は推測しない。

## 1. 大学の教材

### MIT 6.006 Introduction to Algorithms（現在の番号は 6.1210）

- 最新の開講: Spring 2026 として 6.1210 が載っている（https://eecsis.mit.edu/who_is_teaching_what.pcgi?semester=S&year=2026）。現行の講義サイトは未確認
- 独学に使う教材: OCW Spring 2020 https://ocw.mit.edu/courses/6-006-introduction-to-algorithms-spring-2020/（CC BY-NC-SA 4.0）
- 講義の番号と題名（2026-12-17、https://ocw.mit.edu/courses/6-006-introduction-to-algorithms-spring-2020/video_galleries/lecture-videos/）: 1 Algorithms and Computation、2 Data Structures and Dynamic Arrays、3 Sets and Sorting、4 Hashing、5 Linear Sorting、6 Binary Trees, Part 1、7 Binary Trees, Part 2: AVL、8 Binary Heaps、9 Breadth-First Search、10 Depth-First Search、11 Weighted Shortest Paths、12 Bellman-Ford、13 Dijkstra、14 APSP and Johnson、15〜18 Dynamic Programming（Part 1〜4）、19 Complexity、20 Course Review、21 Algorithms—Next Steps
- 課題: Problem Set 0〜8。問題・解答 PDF、Python テンプレートがある
- 言語: Python 3 が前提。教科書は CLRS（必須ではない）
- 内容: 計算量解析、配列・ソート・ハッシュ・二分木・AVL・二分ヒープ、BFS・DFS・Bellman-Ford・Dijkstra・Johnson、動的計画法
- 本カリキュラムでの扱い: 実装は C・C++・Rust・Go で行う。解答 PDF は自分の解答を確認するときだけ見る

### MIT 6.1810 Operating System Engineering

- 最新の開講: Fall 2026 https://pdos.csail.mit.edu/6.1810/（資料の多くは 2025 版のコピー）。内容を全部確認できたのは Fall 2025 https://pdos.csail.mit.edu/6.1810/2025/schedule.html
- Lab: util, syscall, pgtbl, traps, cow, net, lock, fs, mmap（2026 は lock と net の順序が逆）
- 言語・ツール: C、xv6（RISC-V）、QEMU 7.2+、GDB 8.3+（https://pdos.csail.mit.edu/6.1810/2025/tools.html）
- 課題コード: `git clone git://g.csail.mit.edu/xv6-labs-2025`
- 公開条件: 「解答を GitHub などの公開サイトに置かない」と明記されている（https://pdos.csail.mit.edu/6.1810/2025/general.html）。学外者が利用してよいかの記載は未確認
- ライセンス: xv6 は MIT License（https://github.com/mit-pdos/xv6-riscv/blob/riscv/LICENSE）
- 教科書: xv6 book https://mit-pdos.github.io/xv6-riscv-book/

### MIT 6.5840 Distributed Systems

- 最新の開講: Spring 2026 https://pdos.csail.mit.edu/6.824/schedule.html
- Lab: 1 MapReduce、2 Key/Value server、3 Raft（3A〜3D）、4 KV Raft（4A、4B+C）、5 Sharded KV（5A、5B+C+D）
- 言語: Go 1.22 以降（https://pdos.csail.mit.edu/6.824/labs/go.html）。課題コードは `git://g.csail.mit.edu/6.5840-golabs-2026`
- 公開条件: 「コードを公開しない。GitHub に置くなら private にする」（https://pdos.csail.mit.edu/6.824/general.html）。課題コードのライセンスは未確認
- AI ツール（2026-12-19 に general.html の Collaboration policy で確認）: 禁止の文はない。「AI に書かせると、その分 lab から学ぶことが減る」「提出したコードは全部、説明できることを求める」とある。本カリキュラムでは、エージェントが書いた解答を学習者が読んで説明できるようにする（解答は labs/ のみ）
- 論文（講義順）: MapReduce, GFS, Paxos, Go, Raft (extended), Linearizability, ZooKeeper, 6.033 Ch.9, Spanner, Chain Replication, FaRM, IronFleet, Memcache at Facebook, On-demand Container Loading, Ray, SUNDR, Bitcoin, PBFT

### Stanford CS144 Computer Networking

- 最新の開講: Fall 2026 https://cs144.github.io/
- Checkpoint: 0 Networking warmup（webget、ByteStream）、1 Reassembler、2 TCP receiver、3 TCP sender、4 実ネットワークの計測、5 Network interface、6 IP router、7 総合
- 言語・ビルド: C++23、CMake 3.24.2 以上。採点は Ubuntu 26.04 / g++ 15.2.0（https://cs144.github.io/assignments/check0.pdf）
- 課題コード: https://github.com/cs144/imp（旧 Minnow リポジトリは 404）
- 公開条件: README に「解答を誰も公開しないことを条件に一般に公開する」とある。ライセンスと学外者向けの採点は未確認
- 参考書（任意）: Kurose & Ross、Peterson & Davie、Saltzer & Kaashoek ch.7–8

### Stanford CS143 Compilers

- 最新の開講: Spring 2026 https://web.stanford.edu/class/cs143/
- 課題: Cool 言語のコンパイラ。PA1 字句解析（flex）、PA2 構文解析（bison）、PA3 意味解析、PA4 コード生成（spim）、PA5 最適化（任意）
- 言語: C++（https://web.stanford.edu/class/cs143/handouts/PA1.pdf）
- 公開条件: 課題コードを学外者が入手できるかは未確認（提出は Stanford の計算機上）。本カリキュラムでは課題を直接は使わず、独自演習を設計する

### CMU 15-213/513 Introduction to Computer Systems

- 最新の開講: Fall 2026 https://www.cs.cmu.edu/~213/
- Lab: cprogramming, data, bomb, attack, cache, malloc（checkpoint と final）, tsh（shell）, proxy, sfs（内容は未確認）（https://www.cs.cmu.edu/~213/labs.html）
- 教科書: CS:APP 3rd ed.、K&R 2nd ed.

### CS:APP 3rd edition の Lab

- https://csapp.cs.cmu.edu/3e/labs.html
- Lab: Data, Bomb, Attack, Buffer（旧 IA32）, Architecture（Y86-64）, Cache, Performance, Shell, Malloc, Proxy
- 公開条件: 解答なしの配布物は独学者も入手できる。解答は教員にのみ提供。ダウンロードには CS:APP のアカウントが必要。ライセンスは未確認
- 注意: Bomb / Attack Lab の配布バイナリは x86-64。Apple Silicon 上の Docker（arm64）では直接実行できない（エミュレーションで動くかは未検証）

### CMU 15-445/645 Database Systems

- 最新の開講: Fall 2026 https://15445.courses.cs.cmu.edu/fall2026/assignments.html
- Project: P0 C++ Primer、P1 Buffer Pool Manager、P2 Database Index、P3 Query Execution、P4 Concurrency Control
- 言語・ビルド: C++20（https://15445.courses.cs.cmu.edu/fall2026/faq.html）、CMake。推奨・採点環境は Ubuntu 24.04
- 課題コード: https://github.com/cmu-db/bustub（MIT License）
- 学外者の採点: Gradescope に CMU 外の学生向けの登録がある（登録方法と条件は FAQ を参照）。CMU の締切後に開く。参加には `gradescope_sign.py` で同意書への署名が必要
- 公開条件: 実装を公開リポジトリに置かない。public fork をしない。違反すると採点から除外される
- コーディングエージェント: P1・P2 は使用禁止、P3・P4 は振り返りの提出を条件に使用可（CMU の受講者向けの規則）。本カリキュラムでもこれに従い、P1・P2 ではエージェントは解答コードを書かず、概念のヒントだけを出す
- 教科書: Silberschatz, Database System Concepts 7th ed.

### OSTEP Operating Systems: Three Easy Pieces

- https://pages.cs.wisc.edu/~remzi/OSTEP/（PDF は無料、v1.10）。ライセンスの記載は未確認
- Projects: https://github.com/remzi-arpacidusseau/ostep-projects（Unix utilities, shell, allocator, web server, parallel zip, MapReduce, fs checker, xv6 の scheduler・kernel threads など）
- Homework: https://github.com/remzi-arpacidusseau/ostep-homework（主に Python のシミュレータ）

## 2. 企業の実務事例

本文の取得は一部のみで、多くは検索結果の要約に基づく。各モジュールの開始時に本文を読んで確認する。

| モジュール | 事例 | 組織・年 | URL |
|---|---|---|---|
| 00 | BOLT（リンク後のコード配置最適化） | Meta 2018 | https://engineering.fb.com/2018/06/19/data-infrastructure/accelerate-large-scale-applications-with-bolt/ |
| 00 | x86_64 と arm64 のアーキテクチャ差 | Apple | https://developer.apple.com/documentation/apple-silicon/addressing-architectural-differences-in-your-macos-code |
| 01 | Swiss Tables Design Notes | Google/Abseil | https://abseil.io/about/design/swisstables |
| 01 | F14 ハッシュテーブル | Meta 2019 | https://engineering.fb.com/2019/04/25/developer-tools/f14/ |
| 01 | TCMalloc Temeraire（hugepage 対応アロケータ） | Google 2021 | https://www.usenix.org/conference/osdi21/presentation/hunter |
| 02 | Borg | Google 2015 | https://research.google/pubs/pub43438 |
| 02 | Firecracker | AWS 2020 | https://www.usenix.org/conference/nsdi20/presentation/agache |
| 02 | gVisor Security Model | Google | https://gvisor.dev/docs/architecture_guide/security/ |
| 03 | Getting to Go: Go GC の経緯 | Go 2018 | https://go.dev/blog/ismmkeynote |
| 03 | A Guide to the Go Garbage Collector | Go | https://go.dev/doc/gc-guide |
| 03 | .NET 10 GC（DATAS） | Microsoft 2025 | https://devblogs.microsoft.com/dotnet/preparing-for-dotnet-10-gc/ |
| 04 | Maglev | Google 2016 | https://research.google/pubs/pub44824/ |
| 04 | BBR | Google 2016 | https://research.google/pubs/pub45646/ |
| 04 | Katran（XDP/eBPF の L4 LB） | Meta 2018 | https://engineering.fb.com/2018/05/22/open-source/open-sourcing-katran-a-scalable-network-load-balancer/ |
| 05 | Amazon DynamoDB（ATC '22） | AWS 2022 | https://www.usenix.org/conference/atc22/presentation/elhemali |
| 05 | S3 ShardStore（軽量形式手法） | AWS 2021 | https://www.cs.utexas.edu/~bornholt/papers/shardstore-sosp21.pdf |
| 05 | Messenger の MyRocks 移行 | Meta 2018 | https://engineering.fb.com/2018/06/26/core-infra/migrating-messenger-storage-to-optimize-performance/ |
| 05 | Aurora（SIGMOD 2017） | AWS | https://pdos.csail.mit.edu/6.824/papers/aurora.pdf（大学のコピー） |
| 06 | Performance Improvements in .NET 9 | Microsoft 2024 | https://devblogs.microsoft.com/dotnet/performance-improvements-in-net-9 |
| 06 | Bing on .NET 8: Dynamic PGO | Microsoft 2024 | https://devblogs.microsoft.com/dotnet/bing-on-dotnet-8-the-impact-of-dynamic-pgo/ |
| 07 | Timeouts, retries, and backoff with jitter | AWS Builders' Library | https://aws.amazon.com/builders-library/timeouts-retries-and-backoff-with-jitter |
| 07 | Making retries safe with idempotent APIs | AWS Builders' Library | https://aws.amazon.com/builders-library/making-retries-safe-with-idempotent-APIs/ |
| 07 | Spanner | Google 2012 | https://research.google/pubs/pub39966/ |
| 07 | Chubby | Google 2006 | https://research.google/pubs/pub27897/ |
| 08 | SRE Book: Service Level Objectives | Google 2016 | https://sre.google/sre-book/service-level-objectives |
| 08 | Using load shedding to avoid overload | AWS Builders' Library | https://aws.amazon.com/builders-library/using-load-shedding-to-avoid-overload |
| 08 | Google-Wide Profiling | Google 2010 | https://research.google/pubs/pub36575/ |
| 09 | Memory Safe Languages in Android 13 | Google 2022 | https://security.googleblog.com/2022/12/memory-safe-languages-in-android-13.html |
| 09 | Rust in Android: move fast and fix things | Google 2025 | https://blog.google/security/rust-in-android-move-fast-fix-things/ |
| 09 | A proactive approach to more secure code | Microsoft MSRC 2019 | https://msrc.microsoft.com/blog/2019/07/a-proactive-approach-to-more-secure-code |
| 09 | OSS-Fuzz の発表 | Google 2016 | https://opensource.googleblog.com/2016/12/announcing-oss-fuzz-continuous-fuzzing.html |
| 10 | Go Contribution Guide | Go | https://go.dev/doc/contribute |
| 10 | rustc-dev-guide | Rust | https://rustc-dev-guide.rust-lang.org/ |

未確認: Apple のランタイム性能改善の記事（見つからなかった）、etcd・RocksDB の CONTRIBUTING.md の本文、RocksDB の正規リポジトリ（facebook/rocksdb と meta/rocksdb の両方が検索に出た）。

## 3. 職種の要求

- Google SRE: SRE Book の序章（https://sre.google/sre-book/introduction/）によると、SRE の 50〜60% はソフトウェアエンジニアとして採用され、残りは UNIX システム内部と L1〜L3 ネットワークの知識を持つ人が多い。責務は可用性、レイテンシ、性能、効率、変更管理、監視、緊急対応、キャパシティ計画
- Meta Production Engineer、AWS（EC2 Nitro）SDE: 求人本文は取得できなかった（JavaScript で描画される、またはリダイレクトされる）。検索結果の要約では、UNIX/Linux の基礎、TCP/IP、Python・C++・Go、システム設計と信頼性が挙がっている。現在募集中かは未確認
- 共通して求められる領域: Linux 内部、ネットワーク、分散システム設計、自動化とコーディング、障害対応と信頼性

## 4. roadmap.sh

取得日 2026-12-17。各ページに埋め込まれたノード一覧から項目を取得した（GitHub の kamranahmedse/developer-roadmap は nilbuild/developer-roadmap へ移転しており、階層を表す JSON がなかったため）。照合結果は `docs/CURRICULUM.md` の「網羅性の確認」。

- Computer Science: https://roadmap.sh/computer-science
- Linux: https://roadmap.sh/linux
- Go: https://roadmap.sh/golang
- Rust: https://roadmap.sh/rust
- Backend: https://roadmap.sh/backend
- C++: https://roadmap.sh/cpp
