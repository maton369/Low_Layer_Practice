# 02 計測・検証の記録

## 02-1 Unix のプロセスとファイル（2026-12-18）

### 条件

- Docker `lab`（aarch64、カーネル 7.0.14-linuxkit、THP `always`）。gcc 15.2.0、QEMU 10.2.1、riscv64-linux-gnu-gcc（Ubuntu 26.04）
- 実行: `experiments/02-1/run.sh`、`experiments/02-1/investigate/run.sh`、`labs/xv6-labs-2025` で `make grade`

### util lab の採点

| 状態 | 結果 |
|---|---|
| 課題の Makefile のまま | 6/131（14 項目すべて 30 秒のタイムアウト。QEMU の出力なし） |
| C とアセンブリに `-march=rv64gc` を追加 | **131/131** |

原因の調べ方: QEMU の `-d int` で `_entry` の 0x80000010 に `illegal_instruction`（tval 0x9d4d = 圧縮形式の `mul`）。上流の xv6-riscv（コミット fa2ddcb）は同じ環境で起動し、その Makefile には `-march=rv64gc` がある。

### シェルのパイプのシステムコール（strace -f、sh -c 'ls / | wc -l'）

`pipe2([3, 4], 0)` → `clone`（子 27: `close(3)`、`dup3(4, 1, 0)`、`close(4)`、`execve("/usr/bin/ls")`）→ `clone`（子 28: `dup3(3, 0, 0)`、`close(3)`、`execve("/usr/bin/wc")`）→ 親: `close(4)`、`close(3)`、`wait4`。自作の `pipeline.c` とシェルの結果は一致（19）。

### fork の時間（5 回の最小、µs）

| 親のメモリ | fork + exit + wait | posix_spawn(true) + wait |
|---|---|---|
| 0 MiB | 236.8 | 562.3 |
| 64 MiB | 274.0 | 553.5 |
| 512 MiB | 318.7 | 566.6 |
| 2048 MiB | 222.4 | 469.9 |

posix_spawn の列は `true` の exec を含むので、fork の列とは条件がそろっていない。

### Investigate: fd の引き継ぎ

| 版 | 結果 |
|---|---|
| `pipe()` | 5 秒で打ち切り（exit 124、5015 ms）。ランナーの wchan は `anon_pipe_read` |
| `pipe2(O_CLOEXEC)` | 13 ms で終了、11 バイトを読んだ |

止まっている間の fd（`/proc/<pid>/fdinfo` の flags）: ランナーは fd 3（pipe、読み込み）だけ。sleep（ヘルパー）は fd 3（読み込み）と **fd 4（書き込み、flags=01）**。

### 考察

- 観測した事実: fork の時間は、親のメモリが 2 GiB まで増えてもほぼ変わらなかった。
- 推測: THP（`always`）で大きな領域が 2 MiB のページになり、複製するページテーブルの項目が少ない。THP を `never` にして比べてはいない（sysfs の変更には `lab-priv` が必要）。
- 観測した事実: 無関係の子プロセスが pipe の書き込み側を持つと、読み手は EOF を受け取れない。
