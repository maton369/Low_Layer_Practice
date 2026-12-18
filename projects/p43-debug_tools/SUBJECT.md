# p43-debug_tools: 調べる道具（デバッガ・/proc・strace）

2026-12-18 の外部の評価（`docs/adr/0002-curriculum-review.md`）で「早くから入れるべき」とされた分野を、projects の形で足した課題。学習の順番は p04 の次（`projects/README.md`）。

**状態: 実演あり**。エージェントが実演し、学習者は `docs/debug_tools.md` を読む（学習者が自分で調べる練習は保留。ADR 0002）。

## 目的

プログラムがおかしいときに、コードを眺めて当てるのではなく、道具でプログラムの中を見て、証拠から原因を絞れるようにする。後の課題（malloc・pipex・minishell・xv6・サーバー）の不具合を調べるときに、毎回使う道具の使い方と出力の読み方を、先に身につける。

## 前提

- p01（メモリと番地）、p03（read と fd）、02-1（fork・pipe・fd）

## 内容

`bugs/` の 6 つのプログラムに、よくある不具合を 1 つずつ仕込んである。どれも `-DFIXED` でビルドすると直した版になる。

| プログラム | 不具合 | 使う道具 |
|---|---|---|
| `b1_off_by_one.c` | 確保の 1 バイト不足（ヒープの範囲外の書き込み） | ASan |
| `b2_use_after_free.c` | 解放後の使用 | ASan |
| `b3_crash.c` | NULL の先を読んで落ちる | コアダンプ + gdb |
| `b4_stray_write.c` | 構造体の中のはみ出し（ASan は見つけない） | gdb の watchpoint |
| `b5_fd_leak.c` | fd の閉じ忘れ（Too many open files） | /proc・lsof |
| `b6_hang.c` | pipe の閉じ忘れで止まる | /proc・strace -p・gdb -p |

## 実行

```sh
docker compose run --rm lab bash projects/p43-debug_tools/run_investigations.sh
```

## 説明できるか

1. ASan の報告の「どこで使い、どこで解放し、どこで確保したか」はどう読むか。`located 0 bytes after 8-byte region` から何が分かるか
2. ASan が構造体の中のはみ出しを見つけられないのはなぜか。そのとき何で調べるか
3. 止まっているプロセスが何を待っているかを、/proc と strace でどう見分けるか（状態 S と R、wchan、fd）
4. コアダンプは、どんなときに、再現して調べる方法より役に立つか
5. 「Too many open files」が出たサーバーで、最初に何を見るか
