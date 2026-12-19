# 進捗と再開情報

## 現在の状態（2026-12-18）

- 計画は承認済み。Docker 環境は構築・検証済み（`docs/adr/0001-learning-environment.md`）。amd64 のエミュレーション実行用に `lab-amd64` サービスがある
- モジュール 00・01: 完了
- モジュール 02（OS）: トピックを 9 つに分けた（`02_operating_systems/README.md`）。02-1 Unix のプロセスとファイル（xv6 util lab、131/131）の Step 1〜8 を終えた
- 6.1810 の lab の解答は `labs/xv6-labs-2025` にだけ置く（公開しない）。課題の Makefile に `-march=rv64gc` を足す修正が必要（README に記載）
- 進め方: 予測・実装・調査はエージェントが実演する。00-3 以降は理解度確認を行わず、学習者が読んで質問する（`AGENTS.md` §2）
- 2026-12-18 に、42 のカリキュラムを参考にした `projects/` を追加した（`docs/42_MAPPING.md`、`projects/README.md`）。p01〜p08 は仕様・スターター・テストあり（`make validate` で確認済み）、p09〜p16 は仕様の概要のみ。同日の学習者の指示で、`projects/` もエージェントが解答を書き、学習者が読む形に変えた（`AGENTS.md` §2）。p01-libft の `src/mem.c` を試しに書き、図の形式を確認中
- push はエージェントがサンドボックスの外で実行する（毎回、承認の確認が出る）

## 次にやること

1. **学習者は `projects/` を先に進める（2026-12-18 の学習者の決定）**。p01-libft から順に、エージェントが解答を書き、学習者が読む
   - 図: ソースのコメントは文字の図（番地付きのバイトの実行前後）、前提の知識は `docs/` の Markdown に Mermaid で書く（学習者の指示）。VS Code 拡張 Mermaid Islands は使わない（下の 2026-12-18 の件）
   - p01-libft の解答はすべて書いた（7 ファイル、13283/13283）。各行のコメント（例の値で箱の変化を追う）を全ファイルに付けた。学習者は str.c で「具体の粒度で理解できた」と確認済み
   - p02-ft_printf の解答を書いた（5 ファイル、core・flags とも 36/36、validate OK）。入門は `docs/varargs_basics.md`（AArch64 の va_list の中身を実際に表示）。
   - p03-get_next_line の解答を書いた（3 ファイル、BUFFER_SIZE 1・3・42・1000 万で 129/129、multi も）。入門は `docs/read_basics.md`
   - p04-hexdump の解答を書いた（5 ファイル、15/15、validate OK）。入門は `docs/hexdump_basics.md`（1 MiB で write 80 回 対 システムの hexdump 1265 回）
2. 現在の前提で取り組めるのは p01〜p07（p08 は 02-8 のシグナルの前でも、SUBJECT.md の参考資料を読めば可）
3. 外部の評価（`docs/adr/0002-curriculum-review.md`）を受けて p43〜p47 を足し、学習の順番を p04 → p43 → p45 → p05 に変えた。p01〜p04 の前提の資料に「観測の実演」と「実物を読む」の節を足した（musl・glibc・util-linux のソースは labs/oss/ に取得。scripts/fetch_oss.sh）。
   - p43-debug_tools を作った（6 つの不具合を ASan・コアダンプ・watchpoint・/proc・lsof・strace -p・gdb -p で調べる実演。`docs/debug_tools.md`）。
   - p45-build_link を作った（4 段階、nm、静的ライブラリの取り込みの単位、リンクのエラー、共有ライブラリと探す順番、glibc の dl-load.c）。実演で p01 の Makefile が全部を作り直していると分かり、.c ごとの規則と -MMD に直した。
   - p05-push_swap の解答を書いた（7 ファイル、18/18、validate OK。5 個以下は全順列で確認、100 個 最大 625・500 個 最大 4512）。
   - p06-malloc の解答を書いた（5 ファイル、395879/395879、ls・sort・sed・awk OK、validate OK）。計測で glibc の約 500 倍遅いと分かり、perf で原因を特定して約 4 倍改善（残りは空きのリストがないこと。発展）。
   - p07-pipex の解答を書いた（5 ファイル、発展を含め 14/14、validate OK）。strace -f で bash と比較、xv6 の sh.c と dash の evalpipe を読んだ。未解決: cat big.txt | head -n 1 で cat が SIGPIPE にならない理由。
   - p08-minitalk の解答を書いた（3 ファイル、10/10、validate OK）。応答なしでビットを失う観測、1 ビット 4.5 µs、kernel/signal.c の legacy_queue を読んだ。
   - p44-git_history を作った（dash の履歴で blame・log -L・log -S、このリポジトリの履歴、bisect run）。log -L の関数名の指定が dash では範囲を取り違える（2 対 33 コミット）と分かった。
   - p17-xv6_syscall 完了（make grade 45/45。解答は labs/xv6-labs-2025 の syscall ブランチ、ローカルのコミット 7491e28）。採点の sandbox_path は、中の sh の最初のプロンプトで止められ、exec.sh の中身まで進まないと分かった（notes-syscall.md）。
   - p18-xv6_pgtbl 完了（make grade 41/41。解答は labs/xv6-labs-2025 の pgtbl ブランチ、ローカルのコミット c4b5fdc）。Linux で THP が `always` のとき、1000 ページの書き込みのフォルトが 489 回（= 1000 − 512 + 1）になると観測。
   - p19-xv6_traps 完了（make grade 95/95。解答は labs/xv6-labs-2025 の traps ブランチ、ローカルのコミット ebd1b29）。Linux の arm64 で、ハンドラーの戻り先が vdso の sigtramp、rt_sigreturn が戻した x0 を返すこと、libc の中の戻り先に PAC の署名らしいビットが付くことを観測。
   - p20-xv6_cow 完了（make grade 130/130。解答は labs/xv6-labs-2025 の cow ブランチ、ローカルのコミット 743270d）。Linux で fork 0.99 ms（64 MB）、子の書き込みで 16384 回写す、親は pgreuse +16384 で写さず戻す、子は読むだけでもフォルト（fork が pte_mkold にする。AF をハードウェアが立てないと推測）を観測。
   - p21-xv6_fs 完了（解答は labs/xv6-labs-2025 の fs ブランチ、ローカルのコミット 8aacb02）。元の make grade は bigfile・usertests が制限時間切れで 41/100（失敗した項目はなし）、制限時間だけを延ばした写し grade-lab-fs-slow で 100/100（bigfile 293.6 秒、usertests 363.9 秒）。Linux で ext2 の IND・DIND、ext4 のエクステント、fast symlink、リンクの上限 40 段を観測。
   - p22-xv6_mmap 完了（make grade 170/170。解答は labs/xv6-labs-2025 の mmap ブランチ、ローカルのコミット f090d05）。Linux で fault-around（256 ページで 16 回）、MAP_SHARED の書き込みが munmap 前に read で見える（ページキャッシュの共有）、MAP_PRIVATE は書くときに写すことを観測。
   - p23-supervisor を作った（独自の課題。仕様・テスト 13 項目・スターター・解答 5 ファイル・入門、すべて公開）。make test 13/13、validate OK、わざと誤りを入れた 6 版（tests/mutants.sh）はすべて失敗。テストの「孫に SIGTERM」が、孫のゾンビを kill -0 で生きていると誤判定して不安定だったのを直した。strace で self-pipe の動きと、rt_sigreturn が −EINTR を返すこと（p19）を観測。tini 0.19.0 の reap_zombies を読んだ。
   - p09-minishell を作った（仕様・bash との差分テスト 22 ケースと pty の対話テスト・スターター・解答 10 ファイル・入門、すべて公開）。make test 23/23、validate OK、わざと誤りを入れた 6 版はすべて失敗。bash 5.3.9 は exit abc・exit 1 2・cd a b で終わらずに 2 を返すと観測し、それに合わせた。strace で here document（minishell 一時ファイル・bash 子で pipe・dash 親で pipe と vfork）を比べ、リダイレクトの作成の権限を 0644 から 0666 に直した。
   - p15-strace を作った（仕様・システムの strace 6.19 と比べるテスト 10 項目・スターター・解答 5 ファイル・入門、すべて公開）。make test 10/10（5 回）、validate OK、誤りを入れた 5 版はすべて失敗（結果の変わらない 2 版は外して、理由を docs 6 節に記録）。ld.so の read の行まで strace と同じ。arm64 の x7（入口 0・出口 1、戻すと 0x1234）を観測し ptrace.c の ptrace_save_reg を読んだ。getppid 10 万回で追跡なし 30 ms・strace 6.3 秒・--seccomp-bpf 40 ms。mmap・munmap の回数は ASLR で変わるので比較から外した。
   - p11-container を作った（Go の標準ライブラリだけ。仕様・テスト 12 項目と go vet・go test -race・解答 4 ファイル・入門、すべて公開。lab-priv の root で動かす）。make test 12/12（3 回）、誤りを入れた 5 版はすべて失敗（結果の変わらない MS_PRIVATE の版は外して、理由を docs 6 節に記録）。0.5 CPU で 750〜795 ms、32 MiB で OOM（137）、pids.max はスレッドも数える、PID 1 が終わると残りが消えることを観測。cgroup の remount は bind を付けないと後片付けで busy になると分かった。runc 1.2.0 の pivotRoot（pivot_root(".", ".")）を読んだ。02 の課題はこれで全部終わり。
   - p10-philosophers を作った（仕様・ログのチェッカーと TSan のテスト 17 項目・スターター・解答 6 ファイル・入門、すべて公開）。make test 17/17（5 回）、validate OK、誤りを入れた 5 版はすべて失敗。順番を付けない版は 2 人の速い設定で 3/3 止まり、元のテストでは見逃していた（テストを足した）。gdb で 2 人が互いの futex（expected=2）を待つのを確認し、glibc の __lll_lock_wait を読んだ。nanosleep の遅れは、まれに 15〜44 ms（ホストのスワップ 9 割超）で、余裕 10 ms の設定はときどき死ぬので、テストの余裕を 50 ms にした。ログを証拠にするため、is sleeping をフォークを置く前に書き、回数は書いた後に数える。
   - p24-xv6_lock 完了（make grade 100/100、kalloctest 3 回連続で全部 OK。解答は labs/xv6-labs-2025 の lock ブランチ、ローカルのコミット 1d30ee3）。盗む量を 64 にすると test4 で奪い合いになり FAIL、空のリストのロックを取りに行かないようにして安定。Linux で mutex 380 ms・atomic 190〜230 ms・スレッドごと 16〜20 ms、glibc の rwlock の既定で書く人が 2 秒飢える、/proc/zoneinfo の pageset（batch 63・high）を観測し、mm/page_alloc.c を読んだ。
   - p25-thread_pool を作った（仕様・テスト 11 項目を ASan と TSan の 2 回・スターター・解答・入門、すべて公開）。gcc 15 の TSan は、pthread_cond_wait の中の __sigsetjmp の先頭の bti c で SIGILL になる（sigsetjmp だけでも再現。glibc の aarch64_bti を変えても同じ）ので、TSan は clang で作る。誤りを入れた 6 版はすべて失敗（try_submit の mutex なしの読みは、同時に呼ぶテストを足して初めて TSan が見つけた）。スレッドを毎回作る 1 秒 vs プール 14 ms、背圧で RSS 3 MiB vs 205 MiB、futex 2 万個で 13566 回。libuv の threadpool.c（idle_threads・exit_message）を読んだ。
   - p26-event_loop を作った（約束・ループの単体テスト 10 項目とエコーサーバーのテスト 9 項目・スターター・解答・入門、すべて公開）。誤りを入れた 4 版はすべて失敗（背圧の見張りを止めない誤りは、詰まっている間の CPU を測るテストを足して見つけた。結果の変わらない 2 版は外して docs 6 節に記録）。1 万接続で RSS +2 MB・スレッド 1。LT 10 回 vs ET 1 回。往復ごとの epoll_ctl(MOD) を省いた。Redis の ae.c・ae_epoll.c を読んだ。
   - p27-go_workers を作った（Go。仕様・go test -race のテスト 7 つ・スターター・解答・入門、すべて公開）。誤りを入れた 4 版はすべて失敗（Stream の ctx を見ない送信は、最初のテストがキャンセル後に読み捨てていて見逃した。読まない形に直して見つけた）。リークの例で goroutine 1000 個、pprof が 999 個を同じ行で示す、眠る goroutine は 1 個 2 KiB。errgroup と runtime/chan.go の chansend（sendq・gopark）を読んだ。03 の課題はこれで全部終わり。
   - p28-cpp_containers を作った（C++20。仕様・31 項目のテストを std::vector にも流す・スターター・解答 2 ヘッダ・入門、すべて公開）。誤りを入れた 6 版はすべて失敗（v.push_back(v[0]) の順番は ASan、デストラクタの漏れは LeakSanitizer）。Vec の例外の道で新しい要素を壊し忘れる誤りを、書いている途中で直した。-O2 の機械語で、unique_ptr を値で渡すと番地渡し・呼び出し側で delete（noinline では呼び出しごと消され、noipa で見えた）。libstdc++ の _M_realloc_append を読んだ。
   - p29-cs144 完了（checkpoint 0〜3・5・6 のテストはすべて通過: 11・18・30・37・3・4 項目。解答は labs/cs144 のローカルのコミット 4294e09、push しない）。check1・3 の後半、check4、check7 は講義の環境やほかの受講者が要るのでできない。check3 のテストに合わせ、バイトストリームがエラーの後の書き込みを受け付けるように直した。Linux で ISN と SYN・FIN が番号を 1 つずつ使うこと、win は倍率 2^10 をかける前の値、窓の探りの間隔が 0.21・0.42・0.86 秒と 2 倍ずつ延びる、SYN の送り直しは最初 1 秒間隔（tcp_syn_linear_timeouts = 4）で後に 2 倍、ARP は問い合わせからも覚え基準 30 秒、ip route get の最長一致を観測。tcp_input.c の tcp_data_queue_ofo・tcp_rearm_rto、tcp_timer.c の tcp_retransmit_timer、tcp.h の before() を読んだ。
   - p12-webserv を作った（C++20、p26 の event_loop.c をそのまま使う。仕様・単体テスト 61・サーバーのテスト 36・スターター・解答 5 ファイル・入門、すべて公開）。make test を 3 回続けて全部通過、validate OK、誤りを入れた 7 版はすべて失敗（要求の密輸、chunked の上限、..、location の区切り、パイプライン、slowloris の期限、CGI の期限）。strace で 3 つの要求が 1 回の recvfrom（137 バイト）、CGI の pipe2・clone・dup3・execve・wait4 を観測。応答の頭とファイルの中身が別の sendto だったのを 1 回にまとめた（81+6 → 87 バイト）。普通のファイルの epoll_ctl は EPERM。nginx 1.26.3 の ngx_http_parse_chunked と、CL+TE を 400 にする処理を読んだ。
   - p13-packet_parser を作った（Rust、標準ライブラリだけ。仕様・cargo test 8 つ・tcpdump 4.99.6 との比べ合わせ 7 ファイル 62 行一致・スターター・解答 8 ファイル・入門、すべて公開）。clippy の indexing_slicing を deny、overflow-checks を release でも有効。誤りを入れた 7 版はすべて失敗したが、最初は 3 版を見逃し（でたらめのフレームが境目に当たらない、1 つ目のオプションで切れる記録がない、caplen の検査が別の検査に隠れる）、テストの実行の道具も CARGO_TARGET_DIR を変えるとバイナリを探せなかった。直してから全部見つけた。tcpdump の切り詰めの印が 2 通り（GET の失敗は [|tcp]、LENCHECK は [|tcp]>）になる理由を print-tcp.c で読んだ。20 万パケットで packet_parser 約 250 ms・tcpdump 約 330 ms、出力は同じ。
   - p16-ping を作った（C。仕様・単体 23・名前空間の 3 つのネットワークで iputils 20250605 と形を比べるテスト・netem・特権なし・スターター・解答 3 ファイル・入門、すべて公開）。make test 全部通過、誤りを入れた 7 版はすべて失敗。raw と ping ソケット（ping_group_range、IP_RECVTTL、IP_RECVERR と MSG_ERRQUEUE）の両方を実装し、ping ソケットでは id をカーネルが入れ替える（pid 64 → 53864）ことを観測。iputils に合わせて、応答なしの空行と、答えがそろったら残りの重複を読まない止め方にした。unreachable の比べ合わせが不安定だった原因は、ルーターの ICMP の誤りの間引き（20 回で 1 回だけ返る。route.error_cost はルーターの名前空間にない）。04 の課題はこれで全部終わり。
   - p30-kv_log を作った（Rust、標準ライブラリだけ。仕様・cargo test 9 つ・kill -9 のテスト・スターター・解答 5 ファイル・入門、すべて公開）。make test 全部通過、誤りを入れた 7 版はすべて失敗（最初は「切り替えで番地を戻さない」を見逃した: 開き直した後だけ読むと、読み直しで番地が直るため）。圧縮を途中の 5 か所で止める仕掛けで、古いセグメントを小さい順に消す理由を確かめた。fdatasync で put が約 250 倍遅い（2400/s 対 61 万/s）、Dirty が sync で消える、kill -9 では ok を返した書き込みは失われず、230 バイトのレコードは切れない（40 回で 0）が 128 MiB の write は 2 MiB の倍数で途中で止まる（5 回とも）を観測。LevelDB の log_reader.cc を読んだ。電源の断は未確認。
   - p31-btree を作った（Rust、標準ライブラリだけ。仕様・cargo test 8 つ（BTreeMap との比べ合わせ約 6 万回と不変条件 5 つ）・スターター・解答 4 ファイル・観測・入門、すべて公開。BusTub とは独自の設計: LRU と Clock、写しで受け渡し）。make test 全部通過、誤りを入れた 7 版はすべて失敗。順番に入れると葉の埋まり 50.2%・でたらめで 71.0%、範囲検索は葉の鎖で 59 ページ対キーごとに 30000、スキャンでよく読むページが LRU・Clock とも追い出される（get 1 周あたり 0 → 49 ページ）を観測。bbolt は借りずにまとめ、FillPercent で順番の書き込みに備える。最初の観測 4 は、よく読むキーが 470 枚の葉に散ってキャッシュに載らず、意味のない比べ方だったので直した。
   - p32-mvcc を作った（Rust、標準ライブラリだけ。CRC は p30 を使う。仕様・cargo test 7 つ・スターター・解答 3 ファイル・観測・入門、すべて公開）。make test 全部通過、誤りを入れた 7 版はすべて失敗（「WAL の前に見せる」誤りは、WAL の失敗を起こせないので確かめられず外した）。カウンター 8 スレッドで LastWriterWins 673/4000、書き込みスキューが Snapshot で 1000/1000、Serializable で 0、fsync ありで 1894 commit/秒、fsync 中も読みは 99% 250 ns、長いトランザクションで gc が 0 を観測。commit の最大 1.66 秒は Mutex の不公平と推測（未確認）。Badger の hasConflict を読んだ。
   - p46-db_ops を作った（PostgreSQL 17.11、手元にあった postgres:17-alpine を --memory 1g --cpus 2 で 1 つだけ。実演 6 節・14 の確かめ・入門、すべて公開）。make test を 3 回全部通過。インデックスで 11.6 → 0.13 ms、使われない 3 つ（列に計算・95% の行・関数）、古い統計の見積もり 1 行対実際 20 万行、デッドロックは後から待った B が止まる（proc.c の CheckDeadLock で確かめた）、READ COMMITTED のロスト更新 110 と REPEATABLE READ の直列化の失敗、SERIALIZABLE で書き込みスキューを防ぐ、1 回の pg_dump は表をまたいで一貫（表ごとは 51 ずれる）、ALTER の錠の待ち行列で普通の SELECT が 1408 ms 止まり lock_timeout で 3 ms、DEFAULT random() は表を書き直す、N+1 は 201 文 41 ms 対 1 文 15 ms を観測。途中で、int のあふれ・PID 1 の sh の wait・弱いバックアップの確かめ・grep で失敗を見逃す make test を直した。
   - p33-bustub は保留（2026-12-19 の学習者の決定）。labs/bustub（820bcaf）で、表がバッファプール（P1）を通して読み書きし、P1・P2 がスターターで UNIMPLEMENTED と確かめた。P3・P4 は P1・P2 なしでは動かず、P1・P2 はエージェント不可。学習者が P1・P2 を書いたら再開。05 はこれで区切り。
   - p34-mapreduce 完了（6.5840 Spring 2026 の Lab 1。課題のテスト 7 つが -race 付きで 3 回とも通過。解答は labs/6.5840 のローカルのコミット 9bccc4b、push しない）。AI ツールは禁止ではない（提出したコードを説明できること）と general.html で確かめ SOURCES に記録。誤りを入れた 3 版: 配り直さない版は終わらず、reduce を待たない版は TestWc で失敗、rename を使わない版はテストが通ってしまった（テストは書き込みの重なりをほとんど作らない。rename の効き目は論文と POSIX の約束に頼っている）。論文の 3.3 節・3.6 節を pdftotext で読んだ。
   - p35-kv_server 完了（6.5840 の Lab 2。KV 4・錠 6 のテストが -race 付きで 3 回とも通過。解答は labs/6.5840 のローカルのコミット d7e8135、push しない）。テストはサーバーを別のプロセス（main/kvsrv1d）で起動するので make kvsrv1・make lock1 で動かす（go test だけでは 10 分止まった）。誤りを入れた 4 版はすべて見つかった（ErrMaybe にしない・版を確かめない・錠が読み直さない・mu を取らない）。確かめの道具が timeout の後に残ったプロセスで約 4 時間止まり、出力をファイルに書いて残りを片付ける形に直した。porcupine の checkSingle（バックトラックと cache）を読んだ。2026-12-19 に r・v 系列の計画を追加（docs/CURRICULUM.md §8、ADR 0003）。p36-raft に進んだ（学習者の選択）
   - p36-raft 完了（6.5840 の Lab 3、3A〜3D。課題の 28 のテストが -race 付きで 3 回とも通過、全体で約 400 秒。解答は labs/6.5840 のローカルのコミット c3ced4f、push しない）。TestCount3B が最初に失敗した（commit のたびに送り直して RPC 48 回、上限 42）。Makefile が RUN を引用符で囲まないので、-run の | はパイプになる（3[AB] と書く）。誤りを入れた 5 版: 選挙の制限なし・保存なしは見つかり、1 票の決まりなしは 3A では見つからず 3C で見つかった。Figure 8 の決まりなし（3C を 2 回）と 1 つずつ戻る版は見つからなかった。最初の確かめでは、コンパイルできない版を「見つかった」と数えていたので、ビルドの失敗を分けて判定するよう直した。etcd の raft 3.6.0 の maybeCommit・findConflictByTerm を読んだ。p37-kv_raft に進んだ（学習者の選択）
   - p37-kv_raft 完了（6.5840 の Lab 4、4A〜4C。rsm 8・kvraft 22 のテストが -race 付きで 3 回とも通過。解答は labs/6.5840 のローカルのコミット 3427a79、push しない。p36 の Raft は変えていない）。重複の除去の表は持たず、版の番号で送り直しを断る（スナップショットは値と版だけ）。誤りを入れた 6 版はすべて見つかった（Get をログに通さない・op の id を比べない・term を見ない・再起動でスナップショットを読まない・取らない・ErrMaybe にしない）。ErrMaybe の版はテストが失敗を報告した後に終わらず、600 秒で打ち切った。TestSpeed4B 21 秒対 TestSpeed4C 5 秒。etcd 3.6.0 の pkg/wait と linearizableReadLoop（ReadIndex）を読んだ。07 はこれで区切り（Lab 5 は任意）。計画の必修の読解に進んだ（学習者の選択）
   - v00-vuln_method を作った（実演あり）。手順（一次情報の種類、修正の前と問題を入れたコミットを読む理由、影響する版の確かめ方、記述の種類、安全の規則）、14 項目の雛形、実例 curl CVE-2026-111951（-O -J が既存のファイルを切り詰めた。2026-12-09 公開、Low、CWE-73）。curl の HTML・JSON・OSV で記録が一致、CVE.org の API は 404。GitHub の比較の API で 7.61.1〜8.23.0 を確かめた。問題を入れた 2018 年のコミットは、別の不具合を直す変更だった。道具 tools/in_release.sh（merge-base と patch-id で cherry-pick の持ち込みも見つける）を TDD で作り、make test が通る（patch-id の段を外すとテストが失敗することも確かめた）。スワップ 94% のため curl の clone はしていない（枝の版の修正は未確認）。r01 に進んだ（学習者の承認）
   - r01-linux_paths を作った（実演あり）。Linux v7.3（arm64）を読み、read（overlayfs → ext4 → filemap_read、外れで先読み）・epoll（ep_insert で相手の待ち行列に ep_poll_callback、ep_poll で眠る）・fork と COW（__copy_present_ptes で両方を書き込み禁止、do_wp_page で写すか使い回すか）・EEVDF（締め切りの順の赤黒木を最小 vruntime で拡張、資格のある中で最早の締め切り）を、ファイル・関数・行で対応づけ、xv6 との対応表を作った。7.0.14-linuxkit の ftrace（function だけ）で観測: 外れの回だけ page_cache_sync_ra → read_pages → ext4_readahead、epoll の呼び戻しは書いた側の文脈、COW の PFN は fork 後に共有・子が書くと変わる・親は使い回す（400 回以上で 1 回だけ親も写した）、nice 0 : 5 = 75.3% : 24.7%（重みの比と一致）。読んだ 48 関数のうち 15 は記録できない（埋め込み・noinstr と推測）。コンテナの /proc/sys は読み取り専用で drop_caches を書けず、dd iflag=nocache（sync の後）で 1 ファイルだけ捨てた。make check（Sanitizer 付き）が通る。次は r02（コンテナの実行の連鎖）
4. 02-2 以降のモジュールも projects の課題（p17〜p47）として進める（2026-12-18 の学習者の指示）。順番は `projects/README.md` の「学習の順番」。p08 の次は p44、その次が p17（xv6 の syscall lab。解答は labs/ のみ）
5. p09〜p16 のテストとスターターは、前提のモジュールに着いたときに作る（`projects/README.md` の一覧）

## 記録

- 2026-12-18: プロセス数が上限（約 2600）に達し、PC が操作できないほど重くなった。主因は VS Code 拡張 Mermaid Islands 0.2.1 が描画のたびに起動した headless Chrome が終了せず残ったこと。報告: https://github.com/primenumber/vscode-mermaid-islands/issues/8 。対策は `AGENTS.md` §7。安全面の懸念（コメントの中身を `--no-sandbox` の Chrome の JavaScript に、ほぼエスケープなしで埋め込む）は未報告。報告するなら公開の Issue ではなく非公開の経路で

- 2026-12-18: Bash のツールで 600 秒を超えてバックグラウンドに移った `docker compose run` は、ハーネスが「完了」と知らせた後もコンテナが動き続けることがある。続けて別のコンテナを起動すると、2 つが同時に同じ fs.img を使い、QEMU が「Failed to get "write" lock」で起動できなかった（p21）。長い処理の後は `docker ps` で終わったことを確かめ、必要なら `docker wait <名前>` で待つ

## 未解決の疑問

- r01: COW の観測で 1 回だけ親も写された理由（ほかの CPU の LRU のキャッシュの参照と推測）。ftrace の set_ftrace_pid を記録の前に書くと何も記録されなかった理由。記録できない 15 関数が埋め込みか noinstr かの区別
- v00: curl CVE-2026-111951 の枝の版（8.14.4・8.16.3・8.20.3）の修正のコミットと、CVE.org の記録（API は 404、2026-12-19）
- p37: TestSpeed4B（21 秒）が TestSpeed4C（5 秒）より遅いのは、p36 の Raft が persist のたびにログ全体を符号化するため（ログが伸びると 1 回の保存が長くなる）と推測。未確認
- p35・p37: ErrMaybe まわりの誤りの版で、テストが失敗を報告した後にプログラムが終わらなかった。課題のテストがテスト以外の goroutine から Fatalf を呼ぶため（go vet の警告）と推測。未確認
- p36: 「Figure 8 の決まりを外した版」を課題のテストは見つけなかった（3C を 2 回）。Figure 8 の順（前の term のエントリを過半数に複製 → commit 直後にリーダーが落ちる → 持たないピアが選ばれて上書き）を狙って起こすテストを書けば見つかるか、未確認（`projects/p36-raft/docs/raft_basics.md` 6 節）
- p29: Linux の SYN の送り直しで、1 秒の間隔が tcp_syn_linear_timeouts（4）より 1 回多い 5 回続き、tcp_syn_retries（6）より 1 回多い 7 回送り直した。total_rto を数える時点と retransmits_timed_out の判定は未読（`projects/p29-cs144/docs/tcp_basics.md` 5 節）

- この環境（M4 上の Docker VM）のキャッシュラインは 64 か 128 か。偽共有は 64 バイト単位、stride の曲がり角は 128 バイトで、どちらの説でも説明できない観測が残った（`00_computer_systems/00-4_walkthrough.md` §3）。ネイティブ環境のハードウェアカウンタがあれば確かめられる
- BusTub を Ubuntu 26.04 の GCC 15 / Clang 21 でビルドできるか（05 の前に確認）
- `docker run` と `docker ps` はサンドボックスの除外設定（`docker *`）が効かず拒否された。`docker compose` は通る。原因は未調査
