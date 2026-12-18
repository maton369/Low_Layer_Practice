# 02 operating_systems

プログラムが OS にどう仕事を頼み（システムコール）、OS がプロセス・メモリ・ファイルをどう管理しているかを理解する。xv6（MIT 6.1810）の lab で小さな OS の中を変更し、Linux で同じ仕組みを観測して、実務の障害（fd の枯渇・リーク、シグナル、コンテナの隔離）を調べられるようにする。
対応表と根拠は `docs/CURRICULUM.md` の 02 の節。前提はモジュール 00。

## 進め方と公開の条件

- 予測・実装・調査はエージェントが実演し、理解度確認は行わない（`AGENTS.md` §2）。
- **6.1810 の lab の解答は公開しない**（講義の規則。`docs/SOURCES.md`）。解答のコードは `labs/xv6-labs-2025/`（git 管理外）にだけ置く。このディレクトリの文書には、原理・設計の考え方・観測・採点の結果だけを書き、解答のコードは書かない。
- 課題のリポジトリ: `git clone git://g.csail.mit.edu/xv6-labs-2025 labs/xv6-labs-2025`。lab ごとにブランチ（util・syscall・pgtbl・traps・cow・net・lock・fs・mmap）。
- **この環境での修正**（Ubuntu 26.04 のクロスコンパイラ。2026-12-18 に確認）: 課題の Makefile の C とアセンブリのフラグに `-march=rv64gc` を足さないと、カーネルが `_entry` で不正命令になり起動しない。上流の xv6-riscv の Makefile と同じ設定。詳細は `RESULTS.md` の 02-1。

## トピック

| # | トピック | 6.1810 の lab | 状態 |
|---|---|---|---|
| 02-1 | Unix のプロセスとファイル（fork・exec・pipe・fd・ディレクトリ） | util | 完了（2026-12-18） |
| 02-2 | システムコールの仕組み | syscall | 完了（2026-12-18、45/45。projects/p17） |
| 02-3 | ページテーブル | pgtbl | projects の p18 で進める |
| 02-4 | トラップと割り込み | traps | projects の p19 で進める |
| 02-5 | Copy-on-Write の fork | cow | projects の p20 で進める |
| 02-6 | ファイルシステム | fs | projects の p21 で進める |
| 02-7 | mmap | mmap | projects の p22 で進める |
| 02-8 | シグナル・IPC・リソース制限（Linux） | — | projects の p23（と p08・p09） で進める |
| 02-9 | namespace・cgroups・コンテナ（Linux、`lab-priv`） | — | projects の p11 で進める |

lock lab は 03（並行処理）で、net lab は 04（ネットワーク）で扱う。

**2026-12-18 から、02-2 以降は projects の課題として進める**（学習者の指示。`projects/README.md` の「元のカリキュラムとの接続」）。6.1810 の lab の解答は、これまでと同じく `labs/` にだけ置く。トピックの分け方はエージェントの案（2026-12-18）。

関連する `projects/` の課題: p03-get_next_line、p07-pipex（02-1 の後）、p08-minitalk（02-8 の後）、p09-minishell・p11-container・p15-strace（02 の後半）。`projects/README.md`。

## 02-1 Unix のプロセスとファイル

### 学習目的

プロセスの生成（fork・exec・wait）、fd と pipe とリダイレクト（dup2）、ディレクトリの中身（dirent・stat）を、xv6 と Linux の両方で説明できるようにする。fd の引き継ぎによる「止まる」不具合を、`/proc` と strace で調べられるようにする。

### 対応する教材

- MIT 6.1810 Fall 2025 util lab（sleep・sixfive・memdump・find・find -exec）、xv6 book 1 章（Operating system interfaces）

### 実務での例

- 子プロセスを起動して出力を読むランナー・CI・シェルスクリプトが止まる（fd の引き継ぎ）
- `too many open files`（fd の枯渇。02-8 で扱う）
- コンテナの PID 1 と子プロセスの回収（wait）

### 演習方式（エージェントが実演）

- Build: xv6 の util lab（解答は `labs/` のみ。131/131 点）
- Read: xv6 の `kfork`（`kernel/proc.c`）、pipe（`kernel/pipe.c`）、`fileclose`（`kernel/file.c`）
- Investigate: ジョブは終わっているのに、ランナーが出力を返さない（`experiments/02-1/investigate/`）

原理と予測は `02-1_principles.md`、解説は `02-1_walkthrough.md`、要点は `KEY_POINTS.md`。

### 実務への接続（Step 8）

- Python の PEP 446（新しく作る fd を既定で引き継がないようにした変更）。解説は `02-1_walkthrough.md` §4。

| 場面 | 02-1 の知識 |
|---|---|
| 子プロセスの出力を EOF まで読むと止まる | pipe の書き込み側を誰が持っているかを `/proc/<pid>/fd` で見る。`O_CLOEXEC` で作る |
| サーバーの再起動でポートが使えない | listen ソケットが子プロセスに引き継がれていないか（PEP 446 の例） |
| fork のコスト | ページテーブルの複製。巨大なプロセスから外部コマンドを起動するなら posix_spawn も候補 |
| シェルの `a | b` | pipe → fork × 2 → dup2 → close → exec の順。close し忘れると b が終わらない |
