# 42 のカリキュラムとの対応表

2026-12-18 に学習者の指示で作成。42 Tokyo / 42 の課題を参考に、このリポジトリに足りない「仕様から自分で実装する」課題を `projects/` に追加する。既存のモジュール（00〜10）と大学の課題は置き換えない。課題の進め方は `projects/README.md`。

## 1. 調べた資料と信頼度

| 資料 | 種類 | 確かめたこと（2026-12-18） |
|---|---|---|
| https://42tokyo.jp/curriculum/ | 公式（42 Tokyo） | Common Core は入学後 1 年〜1 年 6 か月。「2025年12月から、基礎カリキュラムの学習内容に「PythonとAI」の学習が大きく増えました」。課題の一覧の表は画像で読めなかった |
| https://42tokyo.jp/news/2026-04-28-dxyea_0379/ | 公式 | 2026-04-28「カリキュラムを強化し"Python"と"AI"を追加」。C によるコンピュータサイエンスの基礎に加えて Python・AI の課題（RAG、ドローンのシステム）を追加。削除・改名された課題名は書かれていない |
| https://42tokyo.jp/document/pdf/42tokyo_pamphlet.pdf | 公式（2026 年 5 月発行） | Common Core のテーマ: C 言語基礎、文字列処理、メモリ管理、ファイル操作、データ構造、アルゴリズム、グラフ理論、関数型、オブジェクト指向、ネットワーク基礎、仮想マシン管理、Linux サーバー構築、並行プログラミング、コンテナ技術、ネットワークプログラミング、Python 基礎、AI 基礎・LLM 活用、RAG、エージェント型 AI、ゲーム開発。**課題名は載っていない**。Advanced のカリキュラムマップ（画像）で判読できたラベルは kfs-1〜、ft_linux、nm、malloc、ft_ls、strace、scop、famine・pestilence・war・death（「コンピューターウイルス開発」として本文にも記載）。分野名はカーネル、UNIX、ネットワーク、システムプログラミング、サイバーセキュリティ、グラフィックスなど |
| https://github.com/42School/norminette | 公式（42School。「Official 42 norminette」） | MIT License。チェッカーのソースで確認した規則: 関数は 25 行以内、1 ファイル 5 関数以内、引数は 4 個以内。他の規則（80 桁、変数の数、制御構文）は未確認 |
| https://github.com/42-school-projects | 非公式（42 Rio の 1 学生、2026-03 更新） | Libft、get_next_line、ft_printf、minitalk、philosophers、push_swap、cub3D、CPP、webserv、Inception、minishell、FdF、ft_transcendence |
| https://github.com/ajordn/42cursus | 非公式（42 Urduliz の 1 学生、2021 年開始） | Circle 0〜6 の表。0: Libft／1: get_next_line、ft_printf、Born2beroot／2: push_swap、minitalk、so_long／3: Philosophers、minishell／4: NetPractice、cub3d、CPP Modules、Inception、ft_containers、webserv、ft_irc／6: ft_transcendence |
| https://github.com/MatthieuGillieron/cursus | 非公式（42 Lausanne の 1 学生） | 各課題の 1 行の説明（例: minitalk「Client/server data transfer using UNIX signals.」） |

**区別**:
- 「従来の Common Core」の課題名と順序は非公式の資料だけから分かる。キャンパスと年度で違いがある（pipex・FdF・fract-ol・miniRT は上の 3 資料の一部にしか出てこない。従来の Circle 2〜4 で選択課題だったと言われるが、公式資料では確かめていない）。
- 42 Tokyo の 2026 年版 Common Core の課題名は公開されていない。上の課題名が現在の 42 Tokyo で使われているかは未確認。
- 42 の課題文（subject）そのものは読んでいない。以下の課題の仕様は、公開されている概要（1 行の説明）から、このリポジトリの目的に合わせて独自に設計した。学生の解答コードは読んでいないし使っていない。

## 2. 対応表と分類

分類: **既存**（このリポジトリにすでにある）／**拡張**（既存のトピックの続きとして `projects/` に追加）／**新規**（足りないので `projects/` に追加）／**対象外**（理由付き）。

### 基礎・Piscine 相当

| 42 の内容 | このリポジトリ | 分類 |
|---|---|---|
| ビット演算・整数表現・エンディアン | 00-1（wire）、00-2（floatbits） | 既存 |
| ポインタ・配列・文字列・メモリ操作 | 00-3〜00-5 で部分的。libc の文字列・メモリ関数の自作はない | 新規 → `p01-libft` |
| 再帰・連結リスト・スタック・キュー | 01-1〜01-2 | 既存（`p01-libft` の連結リストは Libft との互換のため含める） |
| Makefile・静的／動的ライブラリ | 00-5（リンク・soname） | 拡張 → 各課題の Makefile で `.a` を作る。共有ライブラリは `p06-malloc` |
| シェルスクリプト・Unix コマンド | 各実験の run.sh | 既存（独立した課題にしない） |

### 標準ライブラリ・ファイル操作

| 42 | このリポジトリ | 分類 |
|---|---|---|
| Libft | なし | 新規 `p01-libft`（後続の C の課題で再利用する） |
| ft_printf | なし（可変長引数・書式解析） | 新規 `p02-ft_printf` |
| get_next_line | なし（fd とバッファ管理） | 新規 `p03-get_next_line` |
| malloc（Advanced） | 01-7 はプールとアリーナのみ | 拡張 `p06-malloc`（汎用の malloc/free/realloc を LD_PRELOAD で差し替え） |
| hexdump | 00-5 の ELF リーダーが近い | 拡張 `p04-hexdump`（`hexdump -C` 互換） |

### アルゴリズム・システムプログラミング

| 42 | このリポジトリ | 分類 |
|---|---|---|
| push_swap | 01-4（ソート） | 拡張 `p05-push_swap`（操作の回数の制約付きのソート） |
| pipex | 02-1（fork・exec・pipe・dup2 の観測） | 拡張 `p07-pipex` |
| minitalk | 02（シグナルは未着手） | 新規 `p08-minitalk` |
| minishell | 02-1 の延長 | 新規 `p09-minishell`（仕様のみ。テストは 02 の後半で作る） |
| Philosophers | 03（並行処理） | 新規 `p10-philosophers`（仕様のみ。テストは 03 の開始時に作る） |

### Linux・ネットワーク・インフラ

| 42 | このリポジトリ | 分類 |
|---|---|---|
| Born2beroot | Docker 環境（ADR 0001）。仮想マシンの構築・LVM・sudo の設定は扱っていない | 対象外（理由: macOS ARM64 で仮想マシンの課題を用意すると環境が大きく増える。ユーザー・権限・サービスは 02 の Linux の観測で扱う） |
| NetPractice | 04（IP・サブネット・ルーティング） | 04 の演習に含める（独立した課題にしない） |
| webserv | 04 で CS144・net/http を扱う予定 | 新規 `p12-webserv`（解答あり。p26 のイベントループの上に作る） |
| ft_irc | 04 | 対象外（webserv と学ぶことが重なる。プロトコルの解析・複数クライアントは webserv で扱う） |
| Inception | Docker Compose（ADR 0001）、02 の namespace・cgroups | 対象外（Compose の構成作業が中心で、内部原理は `p11-container` で扱う） |
| コンテナランタイムの自作 | 02（namespace・cgroups） | 新規 `p11-container`（仕様のみ。02 の後半） |
| パケット解析器 | 04（tcpdump） | 新規 `p13-packet_parser`（解答あり。Rust、tcpdump と出力を比べる） |

### グラフィックス・C++

| 42 | このリポジトリ | 分類 |
|---|---|---|
| FdF・fract-ol・so_long・cub3D・miniRT | なし | 新規 `p14-raytracer`（仕様のみ、任意）。miniRT を代表に 1 つだけ。描画は PPM ファイルへの出力にする（MiniLibX と窓の表示を使わない。macOS ARM64 と Docker の両方で動かすため）。他の 4 つは対象外（座標変換・線分描画・フラクタル・レイキャスティングは学ぶことが重なり、学習目的との関連が弱い） |
| CPP Modules 00〜09 | cpp_bridge（BusTub P0、CS144 checkpoint 0） | 拡張（cpp_bridge の開始時に、CPP Modules の主題 RAII・コピー／ムーブ・例外・テンプレート・STL を演習の観点表に入れる。独立した課題は作らない） |

### Advanced（専門課程）から抽出したもの

| 42（パンフレットで判読できたもの） | このリポジトリ | 分類 |
|---|---|---|
| nm | 00-5 の ELF リーダー | 拡張（00-5 の ELF リーダーにシンボルの種類の表示を足す。独立した課題にしない） |
| ft_ls | 02（ディレクトリ・stat） | 対象外（util lab の find と重なる） |
| strace | 02（ptrace） | 新規 `p15-strace`（仕様のみ。02 の後半） |
| ft_ping・ft_traceroute | 04（ICMP・raw socket） | 新規 `p16-ping`（解答あり。C、raw と ping ソケット、iputils と比べる） |
| kfs（Kernel From Scratch） | 02 の xv6 | 対象外（xv6 の lab で同じ原理を扱う） |
| famine・pestilence・war・death（ウイルス開発） | 09 | 対象外（自己増殖するコードの作成は、このリポジトリの安全の方針と目的の範囲外） |
| scop（OpenGL） | なし | 対象外（グラフィックス API の学習は目的と外れる） |

## 3. 学習順序

`projects/` の課題は、前提のモジュールが終わったものから並行して取り組む。

```
00・01 完了 → p01-libft → p02-ft_printf → p03-get_next_line → p04-hexdump
            → p05-push_swap（01-4 の後）
            → p06-malloc（01-7 の後。p01 を使う）
02-1 の後  → p07-pipex（p01・p03 を使う） → p08-minitalk（02 のシグナルの後）
02 の後半  → p09-minishell（p01・p03・p07 を使う）、p11-container、p15-strace
03 の後    → p10-philosophers
04 の後    → p12-webserv、p13-packet_parser、p16-ping
任意       → p14-raytracer
```

p01〜p08 は仕様・スターターコード・テストを用意した。p09〜p16 は仕様の概要だけで、テストは前提のモジュールに着いたときに作る（`projects/README.md` の一覧）。
