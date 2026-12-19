# projects: 仕様から自分で実装する課題（42 型）

42 の課題を参考に、独自に設計した課題。各モジュールで原理を学んだ後に、仕様だけを手がかりに自分で設計・実装・検証する。42 との対応と分類は `docs/42_MAPPING.md`。

## 進め方

- **解答はエージェントが書き、学習者が読んで学ぶ**（2026-12-18 の学習者の指示。最初の「解答は書かない」から変更。`AGENTS.md` §2）。
- 解答の C ファイルのコメントには、メモリの箱（番地付きのバイト）の中身が実行前後でどう変わるかを、文字の図で書く。前提の知識は Markdown の資料に Mermaid の図で書く（p01 は `p01-libft/docs/memory_basics.md`。VS Code の Markdown プレビューか GitHub で見る）。
- 試行中: 1 ファイルずつ書いて学習者が確認する。最初の 1 ファイルは `p01-libft/src/mem.c`。
- 各行の直前に、関数の例の値で「その行で値・箱がどう変わるか」をコメントと図で書く（`AGENTS.md` §5。例: `p01-libft/src/str.c`）。
- 関数の説明（契約・例・図）は、関数の定義の行のすぐ下、本体の先頭にコメントで書く（学習者の指示、2026-12-18）。Doxygen は使わないので `@brief` などのコマンドは書かない。
- 解答の変数名は、何が入っているかが分かる名前にする（`p`・`v` ではなく `bytes`・`fill_byte`。学習者の指示、2026-12-18）。ループの添字の `i` と、ヘッダ・man ページと同じ引数名は残す。
- 読み終えたら、`SUBJECT.md` の「説明できるか」の問いと「発展」の計測・比較に取り組む。`HINTS.md` は、自分で考えてから解答を読むときの手がかりとして残す。

## 実行

すべてコンテナ内で行う。

```sh
docker compose run --rm lab bash -c 'cd projects/p01-libft && make test'
```

| ターゲット | 内容 |
|---|---|
| `make` | `src/` をビルドする（ライブラリまたは実行ファイル） |
| `make test` | テストを ASan・UBSan 付きでビルドして実行する |
| `make validate` | テスト自体の確認（スターターのままでテストが失敗すること、参照用の実装がある課題ではテストが通ること）。採点の仕組みを変えたときに使う |
| `make clean` | 生成物を消す |

C のフラグは `AGENTS.md` §4 と同じ（`-std=c17 -Wall -Wextra -Wpedantic -Werror` と ASan・UBSan）。共通の設定は `common.mk`。

## 課題の構成

```
pNN-name/
├── SUBJECT.md   仕様: 目的・前提・依存・入出力・完了条件・使える関数・説明できるかの問い・発展
├── HINTS.md     段階的なヒント
├── Makefile
├── include/     公開するヘッダ（関数の宣言。変更しない）
├── src/         学習者が実装する（スターターは空の定義）
└── tests/       テストと採点（変更しない）
```

先の課題で作ったものを後の課題で使う（例: `p07-pipex` は `p01-libft` のライブラリをリンクする）。使い方は各 `SUBJECT.md` の「依存」。

## 一覧

| 課題 | 前提 | 状態 |
|---|---|---|
| [p01-libft](p01-libft/SUBJECT.md) | 00、01-1・01-2 | 解答あり（入門: `docs/memory_basics.md`） |
| [p02-ft_printf](p02-ft_printf/SUBJECT.md) | p01 | 解答あり（入門: `docs/varargs_basics.md`） |
| [p03-get_next_line](p03-get_next_line/SUBJECT.md) | p01、02-1 | 解答あり（入門: `docs/read_basics.md`） |
| [p04-hexdump](p04-hexdump/SUBJECT.md) | p01、00-1、00-5 | 解答あり（入門: `docs/hexdump_basics.md`） |
| [p05-push_swap](p05-push_swap/SUBJECT.md) | p01、01-4 | 解答あり（入門: `docs/push_swap_basics.md`） |
| [p06-malloc](p06-malloc/SUBJECT.md) | p01、01-7、00-5 | 解答あり（入門: `docs/malloc_basics.md`、設計: `DESIGN.md`） |
| [p07-pipex](p07-pipex/SUBJECT.md) | p01、p03、02-1 | 解答あり（入門: `docs/pipex_basics.md`） |
| [p08-minitalk](p08-minitalk/SUBJECT.md) | p01、02 のシグナル | 解答あり（入門: `docs/signal_basics.md`） |
| [p09-minishell](p09-minishell/SUBJECT.md) | p07、02 | 解答あり 23/23（入門: `docs/minishell_basics.md`） |
| [p10-philosophers](p10-philosophers/SUBJECT.md) | 03 | 解答あり 17/17（入門: `docs/philo_basics.md`） |
| [p11-container](p11-container/SUBJECT.md) | 02（namespace・cgroups） | 解答あり 12/12（入門: `docs/container_basics.md`。lab-priv の root で） |
| [p12-webserv](p12-webserv/SUBJECT.md) | 04（p29、p26 の後） | 解答あり 単体 61・サーバー 36（入門: `docs/webserv_basics.md`） |
| [p13-packet_parser](p13-packet_parser/SUBJECT.md) | 04（p29 の後） | 解答あり tcpdump と 62 行一致（入門: `docs/packet_basics.md`） |
| [p14-raytracer](p14-raytracer/SUBJECT.md) | 00-2 | 仕様の概要のみ（任意） |
| [p15-strace](p15-strace/SUBJECT.md) | 02 | 解答あり 10/10（入門: `docs/strace_basics.md`） |
| [p16-ping](p16-ping/SUBJECT.md) | 04（p13、p29 の後） | 解答あり iputils と形を比べる（入門: `docs/ping_basics.md`） |
| [p17-xv6_syscall](p17-xv6_syscall/SUBJECT.md) | 02-2（p03 の後） | 完了 45/45（入門: `docs/syscall_basics.md`。解答は labs/ のみ） |
| [p18-xv6_pgtbl](p18-xv6_pgtbl/SUBJECT.md) | 02-3（p17 の後） | 完了 41/41（入門: `docs/pgtbl_basics.md`。解答は labs/ のみ） |
| [p19-xv6_traps](p19-xv6_traps/SUBJECT.md) | 02-4（p18 の後） | 完了 95/95（入門: `docs/traps_basics.md`。解答は labs/ のみ） |
| [p20-xv6_cow](p20-xv6_cow/SUBJECT.md) | 02-5（p19 の後） | 完了 130/130（入門: `docs/cow_basics.md`。解答は labs/ のみ） |
| [p21-xv6_fs](p21-xv6_fs/SUBJECT.md) | 02-6（p20 の後） | 完了 100/100（制限時間を延ばした採点。入門: `docs/fs_basics.md`。解答は labs/ のみ） |
| [p22-xv6_mmap](p22-xv6_mmap/SUBJECT.md) | 02-7（p21 の後） | 完了 170/170（入門: `docs/mmap_basics.md`。解答は labs/ のみ） |
| [p23-supervisor](p23-supervisor/SUBJECT.md) | 02-8（p08 の後） | 解答あり 13/13（入門: `docs/supervisor_basics.md`） |
| [p24-xv6_lock](p24-xv6_lock/SUBJECT.md) | 03（p20、p10 の後） | 完了 100/100（入門: `docs/lock_basics.md`。解答は labs/ のみ） |
| [p25-thread_pool](p25-thread_pool/SUBJECT.md) | 03（p10 の後） | 解答あり 11/11（入門: `docs/pool_basics.md`） |
| [p26-event_loop](p26-event_loop/SUBJECT.md) | 03（p25 の後） | 解答あり（入門: `docs/loop_basics.md`） |
| [p27-go_workers](p27-go_workers/SUBJECT.md) | 03（p25 の後） | 解答あり（入門: `docs/workers_basics.md`） |
| [p28-cpp_containers](p28-cpp_containers/SUBJECT.md) | cpp_bridge（p01 の後） | 解答あり 31/31（入門: `docs/cpp_basics.md`） |
| [p29-cs144](p29-cs144/SUBJECT.md) | 04（p28、p26 の後） | 完了 checkpoint 0〜3・5・6（入門: `docs/tcp_basics.md`。解答は labs/ のみ） |
| [p30-kv_log](p30-kv_log/SUBJECT.md) | 05（p03 の後） | 解答あり（入門: `docs/kv_basics.md`） |
| [p31-btree](p31-btree/SUBJECT.md) | 05（p30 の後） | 解答あり（入門: `docs/btree_basics.md`） |
| [p32-mvcc](p32-mvcc/SUBJECT.md) | 05（p31 の後） | 解答あり（入門: `docs/mvcc_basics.md`） |
| [p33-bustub](p33-bustub/SUBJECT.md) | 05（p28、p32 の後） | 保留（P3・P4 は P1・P2 の上で動き、P1・P2 はエージェント不可。学習者が P1・P2 を書いたら再開） |
| [p34-mapreduce](p34-mapreduce/SUBJECT.md) | 07（p27 の後） | 完了 7/7（入門: `docs/mapreduce_basics.md`。解答は labs/ のみ） |
| [p35-kv_server](p35-kv_server/SUBJECT.md) | 07（p34 の後） | 完了 KV 4・錠 6（入門: `docs/kv_server_basics.md`。解答は labs/ のみ） |
| [p36-raft](p36-raft/SUBJECT.md) | 07（p35 の後） | 完了 28 テスト（入門: `docs/raft_basics.md`。解答は labs/ のみ） |
| [p37-kv_raft](p37-kv_raft/SUBJECT.md) | 07（p36 の後） | 完了 rsm 8・kvraft 22（入門: `docs/kv_raft_basics.md`。解答は labs/ のみ） |
| [p38-observability](p38-observability/SUBJECT.md) | 08（p12、p26 の後） | 概要のみ。解答: 公開 |
| [p39-incident](p39-incident/SUBJECT.md) | 08（p38 の後） | 概要のみ。解答: 公開 |
| [p40-fuzzing](p40-fuzzing/SUBJECT.md) | 09（p13 の後） | 概要のみ。解答: 公開 |
| [p41-oss_change](p41-oss_change/SUBJECT.md) | 10（p39 の後） | 概要のみ。解答: 公開 |
| [p42-bytecode_vm](p42-bytecode_vm/SUBJECT.md) | 06（任意）（p09 の後） | 概要のみ。解答: 公開 |
| [p43-debug_tools](p43-debug_tools/SUBJECT.md) | 横断（00〜02）（p04 の後） | 実演あり（`docs/debug_tools.md`） |
| [p44-git_history](p44-git_history/SUBJECT.md) | 10（早期にも）（p08 の後） | 実演あり（`docs/git_history.md`） |
| [p45-build_link](p45-build_link/SUBJECT.md) | 横断（00-5 の再訪）（p43 の後） | 実演あり（`docs/build_link.md`） |
| [p46-db_ops](p46-db_ops/SUBJECT.md) | 05（p32 の後） | 実演あり 14 の確かめ（入門: `docs/db_ops_basics.md`） |
| [p47-k8s_basics](p47-k8s_basics/SUBJECT.md) | 08（中優先・任意）（p11、p38 の後） | 概要のみ。解答・実演: 公開 |

## 実物の読解（r 系列）と脆弱性の解析（v 系列）（計画のみ、2026-12-19）

実際に使われているソフトウェアの実装を読む課題（r01〜r51）と、実際の脆弱性を修正のコミットから読む課題（v00〜v12）。**2026-12-19 に学習者の指示で、必修の読解を v00 から始めた。** 作った課題: [v00-vuln_method](v00-vuln_method/SUBJECT.md)・[r01-linux_paths](r01-linux_paths/SUBJECT.md)・[r02-container_chain](r02-container_chain/SUBJECT.md)・[v04-race_toctou](v04-race_toctou/SUBJECT.md)・[v09-sandbox_escape](v09-sandbox_escape/SUBJECT.md)・[r03-go_runtime](r03-go_runtime/SUBJECT.md)・[r04-libuv_node](r04-libuv_node/SUBJECT.md)（実演あり）。ほかは計画のみ。 各課題の詳細・共通の仕様・時間の見積もりは `docs/CURRICULUM.md` §8、決定の理由は `docs/adr/0003-oss-and-vulnerability-reading.md`。

| 区分 | 課題 | 状態 |
|---|---|---|
| 必修（S）読解 | r01 Linux カーネル、r02 コンテナの連鎖（Docker・containerd・runc）、r03 Go のランタイム、r04 libuv と Node.js、r05 V8、r06 Git、r07 PostgreSQL | 計画のみ |
| 必修（S）脆弱性 | v00 進め方、v01 空間のメモリ、v02 時間のメモリ（UAF）、v03 整数、v04 競合・TOCTOU、v05 パス・symlink、v06 プロトコルの解釈、v07 資源の枯渇、v08 JS の生態系、v09 サンドボックスの脱出、v10 サプライチェーン、v11 DB・ミドルウェア、v12 最近の脆弱性の追跡 | v00 実演あり、ほかは計画のみ |
| 発展（A） | r08 NGINX・Caddy、r09 curl、r10 OpenSSL・OpenSSH、r11 Redis、r12 etcd、r13 Kubernetes、r14 パッケージマネージャー、r15 TypeScript、r16 Vite・esbuild・SWC・Next.js、r17 WebRTC、r18 Chromium | 計画のみ |
| 発展（B） | r19〜r40（SQLite、Kafka・RabbitMQ、Prometheus、Bun・Deno、CPython、PHP、JVM、rustc、LLVM、Make 類、デバッガ、エディター・LSP、FFmpeg、動画の配信、ファイルの同期、共同編集、チャット、E2E 暗号、検索、パスワードの管理、Wireshark、Sentry） | 計画のみ |
| 任意（C） | r41〜r51（端末、OBS・Audacity、圧縮、BitTorrent、PDF、画像・3D・CAD、地図、写真、表計算、メール・カレンダー、業務のデータ） | 計画のみ |

## 元のカリキュラムとの接続（2026-12-18 の学習者の指示）

学習者は projects の形（仕様 → 前提の資料 → 各行のコメント付きの解答を読む）のほうが理解しやすいので、元のカリキュラム（`docs/CURRICULUM.md`）の 02-2 以降も、p17〜p42 の課題として進める。モジュールのディレクトリ（`00_computer_systems/` など）は、これまでの記録として残す。

- **非公開の課題**（6.1810・CS144・BusTub・6.5840 の課題）: 講義の規則で解答を公開できない。概要（SUBJECT.md）だけをここに置き、解答は `labs/`（git 管理外）に、同じ各行のコメントの形で書く。前提の資料（原理の説明）は公開してよいのでここに置く。
- **BusTub P1・P2**: CMU の規則でコーディングエージェントの使用が禁止。エージェントは解答を書けないので、同じ概念（バッファプール・B+ 木）を独自の p31 で扱う。P1・P2 は学習者が自分で取り組む任意の課題。

### 学習の順番

番号の順ではなく、前提の順に進める（`docs/CURRICULUM.md` §2 の順序に合わせた）。

```
  00・01 の範囲   p01 → p02 → p03 → p04 → p43 → p45 → p05 → p06 → p07 → p08 → p44
  02 OS           p17 → p18 → p19 → p20 → p21 → p22 → p23 → p09 → p15 → p11
  03 並行処理     p10 → p24 → p25 → p26 → p27
  C++             p28
  04 ネットワーク p29 → p12 → p13 → p16
  05 ストレージ   p30 → p31 → p32 → p46 → p33
  07 分散         p34 → p35 → p36 → p37
  08 性能・障害   p38 → p39 → p47（任意）
  09 安全性       p40
  10 OSS          p41
  任意            p14（00-2 の後）、p42（06）

  r・v 系列の推奨（計画のみ。docs/CURRICULUM.md §8.5。決めるのは学習者）:
  p35 の後に  v00 → r01 → r02 → v04 → v09 → r03 → r04 → v07 → r05 → v02 → v01 → v03 → v08
              → r06 → v05 → v10 → r07 → v11 → v06
  p36・p37 の後に  r12 → r13（A）
  その後     既存の 08・09・10 の順番のまま。A・B・C は前提を満たしたものから
```

## 各課題に共通して足すもの（2026-12-18、外部の評価を受けて）

GPT による評価（`docs/prompts/curriculum_review.md` で依頼。採否は `docs/adr/0002-curriculum-review.md`）のうち、エージェントの側で進められるものを、各課題の標準の構成に加える。学習者が自分で手を動かす部分（AI を使わない修正・予測の練習など）は、学習者の指示で今は行わない。

| 加えるもの | 内容 | 置き場所 |
|---|---|---|
| 記述の種類 | 説明の各記述に【仕様】【環境】【観測】【簡略化】を付ける | 前提の資料（`AGENTS.md` §5） |
| 観測の実演 | 解答を gdb・strace・ASan・perf などで動かし、その出力の読み方を示す | 前提の資料の「観測」の節 |
| 実物を読む | 同じ機能を実際の OSS がどう実装しているかを、入口から目的の処理まで辿って解説する | 前提の資料の「実物を読む」の節 |
| 再訪 | 前の課題の処理を、後の課題で下の層（命令・ページテーブル・キャッシュ・システムコール）から見直す | 後の課題の前提の資料 |

「実物を読む」の題材（予定。辿る範囲は 1 つの機能の入口から目的の処理まで）:

| 課題 | 読む実装 |
|---|---|
| p01-libft | musl libc の文字列・メモリの関数（`src/string/`） |
| p02-ft_printf | glibc か musl の printf の書式処理 |
| p03-get_next_line | glibc の getline（`libio/iogetdelim.c`） |
| p04-hexdump | util-linux の hexdump |
| p06-malloc | glibc の malloc と、TCMalloc か mimalloc |
| p07-pipex・p09-minishell | dash の pipe とリダイレクト |
| p25-thread_pool・p27-go_workers | Go のランタイム（`runtime/proc.go`） |
| p29-cs144 | Linux の TCP（`net/ipv4/tcp_input.c`）を tcpdump と合わせて |
| p12-webserv | nginx の要求の解析（`ngx_http_parse.c`・`ngx_http_request.c`） |
| p13-packet_parser | tcpdump の `print-tcp.c`（相対の番号・切り詰め）と `print-domain.c`（名前の圧縮） |
| p16-ping | iputils の `ping_common.c`（統計・終わり方）と `ping.c`（誤りの列） |
| p30-kv_log | LevelDB の `log_reader.cc`（切れたレコードと CRC の扱い） |
| p31-btree | bbolt の `node.go`（split・rebalance）と `bucket.go`（FillPercent） |
| p32-mvcc | Badger の `txn.go`（読んだキーの衝突の確かめ） |
| p46-db_ops | PostgreSQL の `proc.c`（CheckDeadLock: 見つけた側が自分を止める） |
| p34-mapreduce | MapReduce の論文（OSDI 2004）の 3.3 節・3.6 節 |
| p35-kv_server | porcupine の `checker.go`（線形化可能性の探し方） |
| p36-raft | etcd の raft |

課題の重点（費用に対する効果から、短くしてよいもの）:

- p05-push_swap: 計算量とデータ構造（スタック・ソート）の理解までにする。操作の回数を極限まで減らす工夫は追わない（テストの上限は今のまま）
- p08-minitalk: シグナルと IPC の理解までにする
- p02-ft_printf: 発展のフラグは済んでいるが、これ以上の書式（浮動小数点など）は足さない
- p09-minishell: プロセスの管理を優先し、構文解析は簡略にする
