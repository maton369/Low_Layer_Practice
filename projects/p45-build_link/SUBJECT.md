# p45-build_link: ビルドとリンク

2026-12-18 の外部の評価（`docs/adr/0002-curriculum-review.md`）で「早くから入れるべき」とされた分野を、projects の形で足した課題。学習の順番は p43 の次（`projects/README.md`）。00-5（ELF と ABI）の再訪。

**状態: 実演あり**。エージェントが実演し、学習者は `docs/build_link.md` を読む。

## 目的

`make` でライブラリを作り、後の課題でそれを使うときに、前処理・コンパイル・アセンブル・リンク・実行時の読み込みで何が起きているかを説明できるようにする。リンクのエラーと「共有ライブラリが見つからない」エラーを、自分で読んで直せるようにする。

## 前提

- p01-libft、00-5（ELF）

## 内容

| 節 | 実演 | 道具 |
|---|---|---|
| 1 | 4 つの段階（`-E`・`-S`・`-c`・リンク） | cc、file |
| 2 | オブジェクトファイルのシンボル（`T` と `U`） | nm |
| 3 | 静的ライブラリから .o の単位で取り込まれること | ar、nm |
| 4 | undefined reference・ライブラリの順番・multiple definition | ld のエラー |
| 5 | 共有ライブラリ、NEEDED と SONAME、LD_LIBRARY_PATH、RUNPATH、PLT | readelf、ldd、LD_DEBUG、objdump |
| 6 | Make が変わったファイルだけを作り直す（p01 の Makefile を直した） | make、-MMD |
| 7 | 実物を読む: glibc のローダがライブラリを探す順番 | `elf/dl-load.c` |

## 実行

```sh
docker compose run --rm lab bash projects/p45-build_link/demo/run_demo.sh
```

## 説明できるか

1. `main.o` の `U ft_strlen` は、リンクのどの段階で、何に結び付けられるか。静的リンクと動的リンクで違いは何か
2. `cc -lft main.o` が undefined reference になるのはなぜか
3. 静的ライブラリの一部の関数しか使わないのに、使わない関数も実行ファイルに入るのはなぜか
4. 「cannot open shared object file」が出たとき、何を確かめるか（NEEDED、ldd、LD_DEBUG、探す順番）
5. ヘッダを変えたのに .o が作り直されないと、何が起きるか。`-MMD` は何をするか
