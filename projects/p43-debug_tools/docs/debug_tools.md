# 調べる道具の入門（p43-debug_tools）

プログラムがおかしいとき、コードを眺めて原因を当てるのではなく、**道具でプログラムの中を見て、証拠から原因を絞る** 方法を実演します。題材は、よくある不具合を 1 つずつ仕込んだ 6 つの小さな C のプログラム（`bugs/`）です。どれも `-DFIXED` を付けてビルドすると、直した版になります。

全部の実演は次の 1 行で再現できます。以下の出力は、この環境（aarch64 の Linux のコンテナ、GCC、gdb 17.1）で実際に出たものです【観測】。

```sh
docker compose run --rm lab bash projects/p43-debug_tools/run_investigations.sh
```

## 読む順番

```
  0 docs/debug_tools.md（この資料。0 節の調べ方の順番と、1〜6 節の実演）
  1 bugs/b1_off_by_one.c       ヒープの範囲外の書き込み      ASan
  2 bugs/b2_use_after_free.c   解放後の使用                  ASan
  3 bugs/b3_crash.c            NULL の先を読んで落ちる        コアダンプ + gdb
  4 bugs/b4_stray_write.c      構造体の中のはみ出し          gdb の watchpoint（ASan は見つけない）
  5 bugs/b5_fd_leak.c          fd の閉じ忘れ                 /proc・lsof
  6 bugs/b6_hang.c             止まったまま終わらない         /proc・strace・gdb -p
  7 run_investigations.sh      上の全部を動かす手順
```

各プログラムは、行ごとのコメントで「不具合のある版で何が起きるか」を書いています。先にこの資料の節を読み、次にプログラムを読むと、どの行が原因かを確かめられます。

## 0. 調べ方の順番

| 段階 | すること | 例（6 の「止まる」） |
|---|---|---|
| 症状 | 何がおかしいかを、観測できる言葉で書く | 子は "hello" を書いて終わったのに、親が終わらない |
| 最初の手がかり | 一番安く取れる情報を見る | プロセスの状態は S（眠っている）、wchan は `anon_pipe_read` |
| 仮説 | 手がかりから原因の候補を立てる | pipe の書く側を、まだ誰かが持っている |
| 確かめる | 道具で仮説を確かめる（外れたら仮説を変える） | `/proc/<pid>/fd` に、同じ pipe の 2 つの端（3 と 4）がある |
| 原因 | どの行の何が原因か | 親が `fds[1]` を閉じていない（直した版では b6_hang.c の 24 行目の `close(fds[1])` がある） |
| 直す・再確認 | 直して、症状が消えたことを同じ方法で確かめる | `-DFIXED` で "EOF まで読めた"、終了コード 0 |

症状ごとに、最初に使う道具の目安:

| 症状 | 最初に使う道具 |
|---|---|
| 落ちる（Segmentation fault） | コアダンプを gdb で開く（`bt`）。再現できるなら ASan 付きで動かす |
| 結果がおかしい・値が勝手に変わる | ASan・UBSan。それで出なければ gdb の watchpoint |
| 止まる・終わらない | `/proc/<pid>/stat` の状態、`wchan`、`/proc/<pid>/fd`、`strace -p`、`gdb -p` |
| 「Too many open files」 | `/proc/<pid>/fd` の数、`lsof -p`、`/proc/<pid>/limits` |

## 1. 確保の 1 バイト不足（ASan）

**症状**: 文字列をつなげる関数が、ASan なしでは何事もなく動く（たまたま）。

**ASan の報告**（抜粋）:

```
ERROR: AddressSanitizer: heap-buffer-overflow on address 0xfc1fb93e0018
WRITE of size 6 at 0xfc1fb93e0018 thread T0
    #0 in strcat
    #1 in join bugs/b1_off_by_one.c:26
    #2 in main bugs/b1_off_by_one.c:31
0xfc1fb93e0018 is located 0 bytes after 8-byte region [0xfc1fb93e0010,0xfc1fb93e0018)
allocated by thread T0 here:
    #1 in join bugs/b1_off_by_one.c:19
```

**読み方**:

- `heap-buffer-overflow`: malloc した箱（ヒープ）の外への読み書き。`WRITE of size 6`: strcat が "layer" と 00 の 6 バイトを書いた
- `located 0 bytes after 8-byte region`: 8 バイトの箱の **直後** に書いた。「1 つだけはみ出した」ことが分かる
- `allocated by ... :19`: その箱を確保した行。確保した大きさ（8）と、書いた量（3 + 6 = 9）の差が原因

**原因**: `strlen(a) + strlen(b)` に 00 の分の `+ 1` がない。**修正**: `+ 1` を足す → `lowlayer` と表示され、ASan も何も言わない。

## 2. 解放後の使用（ASan）

**ASan の報告**（抜粋）:

```
ERROR: AddressSanitizer: heap-use-after-free on address 0xfc1fb43e0058
READ of size 8 at 0xfc1fb43e0058 thread T0
    #0 in free_all bugs/b2_use_after_free.c:32          ← 読んだ場所
freed by thread T0 here:
    #0 in free
    #1 in free_all bugs/b2_use_after_free.c:32          ← 解放した場所
previously allocated by thread T0 here:
    #0 in malloc
    #1 in push bugs/b2_use_after_free.c:13              ← 確保した場所
```

**読み方**: 解放後の使用では、ASan は **3 つの場所**（使った・解放した・確保した）を出します。`READ of size 8` は 8 バイト（ポインタ 1 つ。`head->next`）を読んだという意味です。使った場所と解放した場所が同じ 32 行目なのは、`for (; head != NULL; head = head->next) free(head);` の 1 行の中で、free の後に `head = head->next` が実行されるからです。

**原因と修正**: free の前に `next` を別の変数に取っておく（p01 の `ft_lstclear` と同じ）。

ASan は、free した箱をすぐには再利用せず、しばらく「立ち入り禁止」にしておくことで、これを見つけます【環境（ASan の仕組み）】。ASan なしでは、返却した箱の中身がたまたま残っていて動くことが多く、見つけにくい不具合です。

## 3. NULL の先を読んで落ちる（コアダンプと gdb）

**症状**: 設定を読むプログラムが `Segmentation fault (core dumped)` で落ちる。終了コードは 139 = 128 + 11（シグナル 11 番 SIGSEGV で止められた）【環境】。

**コアダンプ**: 落ちた瞬間のメモリとレジスタを書き出したファイルです。上限 `ulimit -c` が 0 だと書かれません。この環境では `ulimit -c unlimited` にすると、作業中のディレクトリに `core` という名前で書かれました（`/proc/sys/kernel/core_pattern` が `core`）【環境】。

```sh
ulimit -c unlimited && ./b3          # 落ちる → core ができる
gdb b3 core                          # 実行ファイルとコアを一緒に開く
```

```
Program terminated with signal SIGSEGV, Segmentation fault.
#0  parse_line (line=0xaaaac3030aa0 "debug") at bugs/b3_crash.c:23
#1  main () at bugs/b3_crash.c:28
(gdb) info locals
eq = 0x0
value = 0x1 <error: Cannot access memory at address 0x1>
```

**読み方**: `bt`（バックトレース。呼び出しの連なり）の `#0` が落ちた場所です。`line` は `"debug"`、`eq` は `0x0`（NULL）、`value` は `0x1` で、gdb も「番地 1 は読めない」と言っています。`'='` のない行で `strchr` が NULL を返し、`NULL + 1` を読んだ、と分かります。

**修正**: `eq == NULL` ならその行を飛ばす。プログラムが終わった後でも、コアがあれば落ちた瞬間の変数を見られるのが、コアダンプの利点です（本番のサーバーで再現できない落ち方を調べるとき）。

## 4. 構造体の中のはみ出し（ASan は見つけない → gdb の watchpoint）

**症状**: 4 人の点数の合計が 100 のはずなのに 0 と表示される。**ASan 付きで動かしても、何も報告されない**。

```
--- ASan 付き:
合計 0（100 のはず）
```

ASan は、配列や malloc の箱の **前後** に立ち入り禁止の箱を置いて見張ります。構造体 `board` の中の `scores[4]` は、配列としては外ですが、構造体の箱の中（すぐ後ろの `total`）なので、ASan の見張りの外です【環境（ASan の仕組み）】。C の規格では、これも未定義動作です【仕様】。

**gdb の watchpoint**: 「`b.total` の中身が変わったら止める」と頼みます。

```
(gdb) watch b.total
Old value = 0    New value = 10     16    for (...) b.total += input[i];
Old value = 10   New value = 30     16    （同じ行）
Old value = 30   New value = 60     16
Old value = 60   New value = 100    16
Old value = 100  New value = 0      23    for (int i = 0; i <= 4; i++) b.scores[i] = ...   ← ここで 0 になった
```

合計の行（16 行目）で 100 になった後、点数を写す行（23 行目）で 0 に変わっています。`total` を書き換える行は 23 行目のどこにもないので、**別の名前（`scores[4]`）で同じ箱に書いた** ことが分かります。原因は `i <= 4`（5 回まわる）。修正は `i < 4`。

「どこで値が変わったか分からない」不具合は、watchpoint で書いた行を直接突き止めるのが近道です。

## 5. fd の閉じ忘れ（/proc と lsof）

**症状**: 同じファイルを繰り返し読むと、`30 回目で失敗: Too many open files` になる（上限を `ulimit -n 32` にして再現）。

```
--- /proc/104/fd の数: 32
--- /proc/104/fd の中身（先頭）
0 -> /dev/null
1 -> pipe:[787895]
10 -> /etc/hostname
11 -> /etc/hostname
...
--- lsof（最後の 3 行）
b5  104 learner  29r  REG  254,1  4  305714 /etc/hostname
b5  104 learner  30r  REG  254,1  4  305714 /etc/hostname
b5  104 learner  31r  REG  254,1  4  305714 /etc/hostname
--- 上限
Max open files            32                   32                   files
```

**読み方**:

- `/proc/<pid>/fd/` には、そのプロセスが開いている fd が 1 つずつ、行き先へのリンクとして並びます。数が上限の 32 と同じで、ほとんどが `/etc/hostname`。**同じファイルが何十回も開いたまま** なので、閉じ忘れと分かります。
- `lsof -p <pid>` は同じ情報を表で出します。`29r` は「fd 29 番、読み取り用（r）」。
- `/proc/<pid>/limits` の `Max open files` が上限（ソフトとハード）。

0・1・2 の 3 つを除いた 29 個（fd 3〜31）を開いたところで、30 回目の open が `EMFILE`（Too many open files）で失敗しました。**修正**: 読んだ後に `close(fd)`。サーバーで「too many open files」が出たときも、まず `/proc/<pid>/fd` の数と行き先を見ます。

## 6. 止まったまま終わらない（/proc・strace・gdb -p）

**症状**: 子の出力を EOF まで読む親が、子が終わった後も終わらない。

**最初の手がかり（/proc）**: 止まっているプロセスの状態を見ます。

```
--- 状態: S（何かを待って眠っている）  wchan: anon_pipe_read
--- /proc/127/fd
0 -> /dev/null
1 -> …/build/b6.out
2 -> pipe:[787896]
3 -> pipe:[788886]
4 -> pipe:[788886]
```

- 状態 `S` は「眠って待っている」（CPU を使っていない）。`R` なら計算し続けている（無限ループの疑い）。
- `wchan`（wait channel）は、カーネルの中のどこで眠っているか。`anon_pipe_read` は「pipe の read で待っている」【環境（カーネルの関数名。版で変わりうる）】。
- fd 3 と 4 が **同じ番号の pipe**（`788886`）を指しています。3 が読む側、4 が書く側。**親自身が書く側を持っている** ので、誰も書かなくても EOF になりません。

**確かめる（strace・gdb）**: 動いているプロセスに後から付きます（attach）。

```
strace: Process 127 attached
read(3, …                                       ← fd 3 の read の途中で止まっている

#0  __internal_syscall_cancel (a1=3, a2=…, a3=64, …, nr=63)
#2  main () at bugs/b6_hang.c:30
```

- strace は、`read(3, ` の途中（まだ戻っていない）を表示しました。
- gdb の `bt` では、`nr=63`（この環境の read のシステムコールの番号【環境】）、`a1=3`（fd 3）、`a3=64`（64 バイトを頼んだ）で、`main` の 30 行目から呼ばれています。`[PAC]` は、AArch64 の戻り番地の改ざん検出（ポインタ認証）が使われている印です【環境】。

**原因と修正**: 親が `close(fds[1])` していない。直すと `hello` → `EOF まで読めた`、終了コード 0。02-1 の Investigate（ランナーが止まる）と同じ種類の不具合です。

## 7. 道具の命令のまとめ

| 道具 | 命令 | 何が分かるか |
|---|---|---|
| ASan | `-fsanitize=address -g` でビルドして動かす | 範囲外・解放後の使用・二重解放。場所と確保・解放の場所 |
| gdb | `gdb ./prog`、`run`、`bt`、`frame N`、`info locals`、`print 式` | 止まった場所と、そのときの変数 |
| gdb | `watch 式`、`watch -l 式` | 値が変わった行 |
| gdb | `gdb ./prog core` | 落ちた後に、落ちた瞬間を調べる |
| gdb | `gdb -p <pid>` | 動いている（止まっている）プロセスに付く |
| /proc | `/proc/<pid>/stat`（3 つ目の値が状態）、`wchan`、`fd/`、`limits`、`maps` | 状態、待っている場所、開いている fd、上限、メモリの配置 |
| lsof | `lsof -p <pid>` | 開いている fd の一覧と種類 |
| strace | `strace ./prog`、`strace -p <pid>`、`-e trace=…`、`-c` | 呼んだシステムコールと引数・戻り値。回数の集計 |

注意: strace と gdb は、どちらも ptrace という仕組みでプロセスに付くので、同時には付けません。また、ptrace で付いている間は LeakSanitizer が動きません（p03 の資料の 5 節）。コンテナの中で ptrace を使うには、`SYS_PTRACE` の権限が要ります（この環境の `lab` に付けてある。`docker-compose.yml`）【環境】。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| バックトレース | backtrace | 今いる関数と、そこまでの呼び出しの連なり（`bt`） |
| コアダンプ | core dump | 落ちた瞬間のメモリとレジスタを書き出したファイル |
| watchpoint | watchpoint | 指定した場所の値が変わったら止める仕組み |
| attach | attach | 動いているプロセスに、後から付いて中を見ること |
| wchan | wait channel | 眠っているプロセスが、カーネルのどこで待っているか |
| EMFILE | — | 「開いている fd が上限に達した」というエラーの番号の名前 |
