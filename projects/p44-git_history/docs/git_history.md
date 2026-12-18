# 変更の理由を履歴から調べる入門（p44-git_history）

コードを読んで「なぜこう書いてあるのか」が分からないとき、答えはコードではなく **履歴**（その行を書いたコミットと、その説明）にあることが多いです。この課題では、git の 4 つの調べ方を、実際のシェル dash（p07 で `evalpipe` を読んだ）と、このリポジトリ自身の履歴で実演します。

```sh
docker compose run --rm lab bash projects/p44-git_history/demo/run_demo.sh
```

dash のリポジトリは `scripts/fetch_oss.sh` で `labs/oss/dash.git` に取得します（git.kernel.org から。約 1.2 MB、626 コミット、v0.5.13.6）。以下の出力は実際に動かしたものです【観測】。

## 読む順番

```
  0 docs/git_history.md（この資料）
  1 demo/run_demo.sh            1〜6 節の手順
  2 demo/make_bisect_repo.sh    6 節の練習用のリポジトリを作る
  3 demo/check_sum.sh           6 節の「良い・悪い」の判定
```

| 知りたいこと | 使う命令 |
|---|---|
| この行は、いつ・どのコミットで今の形になったか | `git blame` |
| この関数（行の範囲）は、どう変わってきたか | `git log -L 開始,終了:ファイル` |
| この文字列は、いつ入った・消えたか | `git log -S'文字列'`（`-G'正規表現'`） |
| どのコミットで動きが変わった（壊れた）か | `git bisect`（`run` で自動化） |
| そのコミットは、なぜそうしたか | `git show コミット`（説明と差分） |

## 1. blame: 行ごとのコミット

`evalpipe`（45 行）の各行が、どのコミットで今の形になったかを、コミットごとに数えました。

```
 41 行  ^05c1076  2005-09-26 Initial import.
  1 行  dc73119e  2005-03-02 Renamed error to sh_error.
  1 行  da534b74  2016-06-07 eval: Return status in eval functions
  1 行  b23ae6de  2023-03-31 jobs: drop unused node parameter in makejob()
  1 行  1713d1d6  2024-07-24 eval: Reset input for pipelines
```

- 41 行は、2005 年にリポジトリに取り込んだときのままです。p07 で読んだ「前の pipe の読む側を渡し、親は渡した端を閉じる」という形は、20 年近く変わっていません。
- `^` が付いたコミットは **境界** です。このリポジトリには、それより前の履歴がありません（dash は git を使う前から開発されていた。「Initial import.」はそれを取り込んだコミット）。blame が `^` を示したら、「ここで履歴が途切れている」という意味で、本当にそのとき書かれたとは限りません。
- `dc73119e` の日付（2005-03-02）が、取り込み（2005-09-26）より前になっています。表示しているのは **作者の日付**（パッチを書いた日）で、リポジトリに入った日（コミットの日付）とは違いうるからです【推測（`--format=%cd` で両方を比べてはいない）】。

blame は「最後にその行を変えたコミット」しか示しません。空白や名前の変更だけのコミットが間に入ると、本当に知りたいコミットが隠れます（`git blame -w` で空白の変更を無視する、`git log -L` で全部の変更を辿る）。

## 2. log -L: 行の範囲の履歴

`evalpipe` の行の範囲（`開始,終了`）を変えたコミットの一覧:

```
1713d1d 2024-07-24 eval: Reset input for pipelines
b23ae6d 2023-03-31 jobs: drop unused node parameter in makejob()
f613f95 2020-01-19 redir: Clear saved redirections in subshell
02a0056 2019-03-03 eval: Reset handler when entering a subshell
da534b7 2016-06-07 eval: Return status in eval functions
dc73119 2005-03-02 Renamed error to sh_error.
05c1076 2005-09-26 Initial import.
```

1 節の blame では 5 つのコミットしか見えませんでしたが、`log -L` では 7 つです（`f613f95`・`02a0056` は、後のコミットで書き換えられた行を変えていた）。`da534b7` の説明:

```
    eval: Return status in eval functions

    The exit status is currently clobbered too early for case statements
    and loops.  This patch fixes it by making the eval functions return
    the current exit status and setting them in one place -- evaltree.
```

`evalpipe` が `return status;` で終了コードを返すようになったのは、case や繰り返しの中で終了コードが早く上書きされる不具合を直すためだった、と分かります。コードだけを見ても、この理由は分かりません。

### 関数名で範囲を指定する方法の落とし穴

`git log -L :関数名:ファイル` と書くと、git が関数の範囲を探してくれます。しかし、dash の `evalcommand`（219 行）では結果が大きく違いました。

```
関数名で指定した場合（:evalcommand:）: 2 コミット
行番号で指定した場合（735,953）: 33 コミット
```

git は「行頭が英字で始まる行」を関数の始まりと見なします。dash の関数の中には、行頭から書かれたラベル（`out:` など）があり、そこを次の関数の始まりと取り違えて、範囲を短く取ったと考えられます【推測（git の既定の関数の見つけ方による。どの行で切れたかは確かめていない）】。**道具の結果が少なすぎると感じたら、別の方法で確かめる** のが大事です。

## 3. log -S: 文字列が入った・消えたコミット

`git log -S'vfork('` は、文字列 `vfork(` の **数が変わった** コミットだけを示します（単に周りを変えたコミットは出ない）。

```
e94a964 2018-05-19 eval: Add vfork support
05c1076 2005-09-26 Initial import.
```

```
    eval: Add vfork support

    This patch adds basic vfork support for the case of a simple command.

 src/error.c |  5 ++++
 src/eval.c  |  6 ++---
 src/exec.h  |  2 ++
 src/jobs.c  | 86 +++++++++++++++++++++++++++++++++++++++++++++++--------------
 src/jobs.h  |  4 +++
 src/trap.c  | 22 +++++++++++++---
 src/trap.h  |  1 +
```

- dash は 2018 年に、単純なコマンドを実行するときに `fork` の代わりに `vfork` を使うようにしました。`vfork` は、子がすぐに `execve` する場合に、親のメモリ（ページテーブル）を写さずに済むので速い、という目的の仕組みです（02-1 の fork のコスト。p07 の strace では clone として現れる）【推測（このコミットの差分は読んでいない。説明は 1 行だけ）】。
- 変更の中心は `jobs.c`（86 行）でした。理由の説明が短いときは、差分（`git show e94a964`）と、そのときのメーリングリストの議論を読みます。
- `Initial import.` も出たのは、そのとき `vfork(` を含む行（使われていない部分か、宣言）がすでにあったからです。

`-G'正規表現'` は、文字列の数ではなく「正規表現に合う行を足したか消したか」で探します。行の中身を少し変えただけのコミットも見つけたいときに使います。

## 4. このリポジトリで: 直した理由を見つける

p45 の実演で、p01 の Makefile が全部のソースをまとめてコンパイルし直していることが分かり、直しました。その書き方（`$(foreach s,$(SRCS)`）がいつ入り、いつ消えたかを `log -S` で探しました。

```
a039fc8 2026-12-18 p45-build_link: build stages, symbols, static archive member pulling, link errors, shared l…
a5cc7df 2026-12-18 projects: 42-inspired spec-driven assignments (p01-p08 with starter/tests/validate, p09-p16…
```

新しい順です。`a5cc7df`（projects を作ったコミット）で入り、`a039fc8`（p45）で消えました。コミットの説明に「何を・なぜ」を書いておくと、半年後の自分（や別の人）が、この方法で理由にたどり着けます。

## 5. bisect: どのコミットで壊れたかを二分探索で探す

`git bisect` は、「良い」コミットと「悪い」コミットを 1 つずつ教えると、その間の真ん中のコミットを取り出して判定させ、範囲を半分ずつ狭めます。40 コミットなら、約 log2(40) ≒ 5.3 回の判定で見つかります。

練習用に、1 から n までの和を表示する `sum.c` を 40 回少しずつ変えたリポジトリを作りました（`demo/make_bisect_repo.sh`）。どこか 1 つのコミットで計算を壊しています。判定は `demo/check_sum.sh`（ビルドして、`sum 10` が 55 なら良い = 終了コード 0、そうでなければ悪い = 1、ビルドできなければ 125 = この版は飛ばす）。

```sh
git bisect start HEAD <最初のコミット>     # 悪い（今）、良い（最初）
git bisect run bash check_sum.sh         # 判定を自動で繰り返す
```

```
判定を実行（5 回）
a2ec9dc… is the first bad commit
    sum: change 27
-  for (long i = 1; i <= n; i++) total += i;
+  for (long i = 1; i < n; i++) total += i;
```

【観測】5 回の判定で、27 番目のコミット（`<=` を `<` にした。作ったときに決めた答えと一致）を見つけました。

**実務で使うときに大事なこと**:

- 判定は自動にする（`run`）。手で「良い・悪い」を答えると間違えやすい。
- 判定は、知りたい症状だけを見る。ほかの理由で失敗する版（ビルドできない）は 125 で飛ばす。
- 性能の悪化を探すときは、判定が「何秒より遅ければ悪い」になる。測定のばらつきで判定がぶれると、違うコミットを指すので、何回か測って中央値を使う（08 で扱う）。

## 6. 実物を読む

この課題は、道具そのもの（git）ではなく、道具で実際のリポジトリの履歴を読むことが中心なので、1〜4 節が「実物を読む」にあたります。git の `bisect` の中身（二分探索の選び方）は読んでいません。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| blame | blame | 各行を最後に変えたコミットを示す |
| 境界のコミット | boundary commit | blame の `^`。それより前の履歴がリポジトリにない |
| 作者の日付・コミットの日付 | author date / committer date | パッチを書いた日と、リポジトリに入った日。違うことがある |
| 二分探索 | binary search | 範囲を半分ずつ狭めて探す方法。n 個なら約 log2 n 回 |
| 回帰 | regression | 前は正しく動いていたものが、変更で動かなくなること |
