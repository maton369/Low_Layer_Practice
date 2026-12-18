# 02-1 解説: util lab、xv6 の fork と pipe、fd の引き継ぎで止まるランナー

演習はエージェントが実演した（`AGENTS.md` §2）。数値は `RESULTS.md` の 02-1。
**6.1810 の lab の解答のコードはここに書かない**（`README.md`）。設計の考え方と、採点・観測の結果だけを書く。

---

## 1. Build: xv6 の util lab（解答は `labs/xv6-labs-2025` のみ）

| 課題 | 設計の要点 |
|---|---|
| sleep | 引数を数に変えて `pause` システムコールを呼ぶだけ。引数がなければエラーを出す。採点は gdb で `sys_pause` に止まることで「本当にシステムコールを呼んだか」を確かめている |
| sixfive | 1 文字ずつ読み、区切り文字（`" -\r\t\n./,"`）で区間を区切る。区間が数字だけでできていれば数として判定する。「xv6」の 6 のように、区切り以外の文字に接した数字は数にしない。ファイルの先頭と末尾も区切りとみなす |
| memdump | 書式の文字ごとにデータを読み進める。データは整数の境界にそろっているとは限らないので、ポインタを整数のポインタに読み替えず、バイト列を写してから値にする（RISC-V では境界外の読み込みは遅いか例外） |
| find | `user/ls.c` と同じく、ディレクトリを read して `struct dirent` を順に読み、`fstat` で種類を調べて再帰する。`.` と `..` は除く。名前の欄は `DIRSIZ` ちょうどだと NUL で終わらないので、写してから比べる |
| find -exec | 見つけるたびに fork し、子で「コマンド + 引数 + 見つけたパス」を exec、親は wait する。exec が失敗したら子は終了する（戻ってきたら失敗） |

### 仕様と採点の食い違い（memdump の p）

lab のページは p を「次の 8 バイトを 64 ビットの整数として 16 進で表示」としている。一方、例と採点の期待値（`echo abcdefgh12345678 | memdump p` → `64636261`）は下位 32 ビットだけ。xv6 の `printf` の `%x` は引数を `uint32` として読む（`user/printf.c`）ので、64 ビットの値を `%x` で表示した結果と一致する。採点に合わせた。

### 採点が最初はすべてタイムアウトした

1. `make grade` の 14 項目がすべて 30 秒のタイムアウト。QEMU の出力は空だった。
2. 採点スクリプトを通さず `make qemu` で起動しても、起動メッセージが出ない。
3. 公開版の xv6-riscv（mit-pdos/xv6-riscv）は同じ環境で起動した → 課題のリポジトリ側の違い。
4. QEMU の例外のログ（`-d int`）: `_entry` の 0x80000010 で `illegal_instruction`（tval 0x9d4d）。逆アセンブルすると圧縮形式の `mul`（`9d4d`）。
5. 公開版の Makefile には `-march=rv64gc` がある。課題の Makefile は C にもアセンブリ（`entry.S` の規則は `$(CC) -g -c` だけ）にも命令セットを指定していない。Ubuntu 26.04 のクロスコンパイラが既定で出す命令（rv64gc にない圧縮命令）を、QEMU の既定の CPU が実行できなかった（推測。コンパイラの既定の命令セットそのものは確かめていない）。
6. C とアセンブリの規則に `-march=rv64gc` を足すと起動し、131/131 点になった。途中で試した `start.c` の変更（ページテーブルの A・D ビットの更新を有効にする、上流にある設定）は不要だったので取り消した。

教訓: 「全部タイムアウト」は個々の解答の誤りではなく環境の問題の兆候。採点の仕組みを通さずに最小の手順（直接起動）で再現し、動く版（上流）と比べて差分を絞った。

---

## 2. Read: xv6 の fork と pipe（`labs/xv6-labs-2025/kernel/`、MIT License）

### `kfork`（`proc.c`）

```c
if(uvmcopy(p->pagetable, np->pagetable, p->sz) < 0){ ... }  // 親のユーザーメモリを子にコピー
*(np->trapframe) = *(p->trapframe);                          // 親のレジスタの値を子にコピー
np->trapframe->a0 = 0;                                       // 子では fork の戻り値を 0 にする
for(i = 0; i < NOFILE; i++)
  if(p->ofile[i])
    np->ofile[i] = filedup(p->ofile[i]);                     // fd の表を複製し、参照数を増やす
```

- fork が「親では子の pid、子では 0 を返す」のは、子のレジスタの a0（戻り値のレジスタ）だけを 0 に書き換えているから。両方とも同じ場所（fork の呼び出しの直後）から実行を再開する。
- xv6 の `uvmcopy` はメモリを実際にコピーする。Linux は Copy-on-Write で、ページテーブルだけを複製する（02-5 で xv6 を Copy-on-Write に変える）。
- `filedup` は `struct file` の参照数（`f->ref`）を増やすだけ。親と子が同じ `struct file` を共有する。

### pipe（`pipe.c`）と `fileclose`（`file.c`）

```c
struct pipe {
  char data[PIPESIZE];   // 512 バイト
  uint nread;            // number of bytes read
  uint nwrite;           // number of bytes written
  int readopen;          // read fd is still open
  int writeopen;         // write fd is still open
};

// piperead
while(pi->nread == pi->nwrite && pi->writeopen){  // 空で、書き込み側が開いている間は
  ...
  sleep(&pi->nread, &pi->lock);                   // 眠って待つ
}
```

- 01-2 のリングバッファの 3 つ目の方式（位置を折り返さずに増やし続け、`% PIPESIZE` で配列の位置を求め、`nwrite − nread` で量を求める）。
- 読み手が待つのをやめる条件は `writeopen == 0`。`fileclose` は `--f->ref > 0` なら何もせずに戻り、参照数が 0 になったときだけ `pipeclose` を呼んで `writeopen = 0` にする。

→ 書き込み側の `struct file` を参照している fd が 1 つでも残っていれば、読み手は永久に待つ。fork した子にも参照が増えるので、子が持っている限り EOF は来ない。§3 の原因そのもの。

---

## 3. Investigate: ジョブは終わっているのに、ランナーが出力を返さない

`experiments/02-1/investigate/`。

### 症状

ランナーは起動時にログを転送するヘルパー（ここでは `sleep 30`）を常駐させ、その後、ジョブ（`echo job output`）を実行して pipe から出力を EOF まで読む。ジョブは一瞬で終わるのに、ランナーは止まり、5 秒の打ち切りで終わった。出力も表示されなかった（stdout がパイプで、異常終了でバッファが消えた。00-3 と同じ）。

### 調査

1. **ランナーはどこで止まっているか**: `/proc/<pid>/wchan` は `anon_pipe_read`。pipe の read で、EOF を待っている。
2. **誰が pipe の書き込み側を持っているか**: `/proc/<pid>/fd` と `/proc/<pid>/fdinfo` の flags。
   - ランナー: fd 3 → `pipe:[454013]`（読み込み）。書き込み側は閉じている（ここは正しい）
   - **sleep（ヘルパー）**: fd 3 → 同じ pipe（読み込み）、**fd 4 → 同じ pipe（書き込み、`flags=01`）**
3. **なぜヘルパーが持っているか**: strace で順序を見る。ランナーは `pipe2([3, 4], 0)` で pipe を作った**後に**ヘルパーを fork している。fork で fd の表が複製され（§2 の `filedup`）、exec しても fd は閉じられない（`O_CLOEXEC` がない）ので、sleep が pipe の両端を持ち続ける。

### 根本原因

pipe の書き込み側の参照が、ジョブとは無関係のヘルパーにも残っていた。ジョブが終わって書き込み側を閉じても参照数は 0 にならず、読み手（ランナー）は EOF を受け取れない。ヘルパーが終わる（30 秒後）まで止まる。

### 修正と再発防止

- 修正: `pipe2(fds, O_CLOEXEC)` で作る。ヘルパーの exec で自動的に閉じられる。ジョブの子は `dup2` で fd 1 に付け替える（dup2 で作った fd には `O_CLOEXEC` が付かないので、exec した後も残る）。13 ms で終わった。
- 他の方法: ヘルパーを pipe を作る前に起動する、子の側で不要な fd を全部閉じる（`close_range`）。
- 再発防止:
  - fd は作るときから `O_CLOEXEC` を付ける（`open` の `O_CLOEXEC`、`pipe2`、`socket` の `SOCK_CLOEXEC`、`accept4`）。Go の標準ライブラリは既定でそうしている（Step 8 と同じ方針。Go のソースは今回確かめていない）。
  - 「子プロセスの出力を待って止まる」ときは、`/proc/<pid>/fd` で、pipe の書き込み側を持つプロセスを探す。

---

## 4. Step 8: 実務の変更を読む（Python の PEP 446）

PEP 446「Make newly created file descriptors non-inheritable」（Victor Stinner、2013-08-05 作成、Final、Python 3.4）https://peps.python.org/pep-0446/

- 要旨: 「Leaking file descriptors in child processes causes various annoying issues and is a known major security vulnerability.」
- 問題の例:
  - 「If a listening socket is leaked to a child process, the socket address cannot be reused before the parent and child processes terminated. For example, if a web server spawns a new program to handle a process, and the server restarts while the program is not done, the server cannot start because the TCP port is still in use.」
  - セキュリティ: 「An untrusted child process might read sensitive data like passwords or take control of the parent process though a leaked file descriptor.」
  - Python の subprocess で、引き継いだ fd による不具合が 4 件（Issue #7213「subprocess leaks open file descriptors between Popen instances causing hangs」など）
- 変更: `open()`、`os.pipe()`、`socket.socket()` などで新しく作る fd を、既定で引き継がない（non-inheritable）ようにした。可能なら `O_CLOEXEC` などで作成と同時に設定する（作成から設定までの間に、別のスレッドが fork する競合をなくすため）。`os.set_inheritable()` で明示的に引き継げる。
- 「This PEP break applications relying on inheritance of file descriptors.」互換性を壊すことを承知で既定を変えた。

**02-1 との対応**: §3 の Investigate は、Issue #7213 の「hangs」と同じ種類の問題。C では今も既定が「引き継ぐ」なので、`O_CLOEXEC` を付けるのはプログラマの責任として残っている。

ここから言えること: Unix の既定（fd は引き継ぐ）は便利だが、プロセスを起動するライブラリやサーバーでは事故のもとになる。言語のランタイムが既定を変えて、利用者が意識しなくても安全になるようにした。

確認した資料: https://peps.python.org/pep-0446/（2026-12-18）。
