# CVE-2026-151720: runc の tmpcopyup が symlink をたどる

`tmpcopyup` のマウントの設定で、runc（ホストの root）が、ボリュームを共有する別のコンテナに、ホストのファイルを読み書きさせられた件です。r02 で読んだ runc の rootfs の用意（`pivot_root` の前）の続きです。v00 の雛形の 14 項目で書きます。

確かめた日: 2026-12-19（公開の翌日）。

## 読む順番

```
  0 docs/race_basics.md
  1 この資料
  2 修正の前: runc v1.5.2 の libcontainer/rootfs_linux.go（doTmpfsCopyUp・reopenAfterMount）と、
     vendor の github.com/mrunalp/fileutils（CopyDirectory・CopyFile）
  3 修正（release-1.5）: 710aeefb → a6bd3b44
  前提: r02 の docs/runc_init.md、v00 の curl の実例（O_EXCL）
```

## 1. CVE の番号と公式の情報

| 項目 | 値 | 種類 |
|---|---|---|
| 番号 | CVE-2026-151720、GHSA-xvf6-j2xc-68w3 | 【公式】 |
| 公式のアドバイザリ | https://github.com/opencontainers/runc/security/advisories/GHSA-xvf6-j2xc-68w3 | 【公式】 |
| CWE | CWE-61（UNIX の symlink をたどる）、CWE-363（symlink をたどれる競合） | 【公式】 |
| 深刻度 | high | 【公式】 |
| 関係する件 | crun にも似た別の問題がある（CVE-2026-133553、GHSA-pr58-cg48-f76c） | 【公式】アドバイザリの記述（crun 側は読んでいない） |

## 2. 報告日・影響する版・修正した版

| 項目 | 値 | 種類 |
|---|---|---|
| 公開 | 2026-12-18 | 【公式】 |
| 影響する版 | 1.0.0-rc3〜1.4.4、1.5.0-rc.1〜1.5.3、1.6.0-rc.1〜1.6.0 | 【公式】 |
| 修正した版 | 1.4.5、1.5.4、1.6.1（1.3.x 以前は、サポートの外で直さない） | 【公式】 |
| 問題を入れたコミット | c7406f707524「Support copyup mount extension for tmpfs mounts」（2016 年、v1.0.0-rc3 で最初にリリース） | 【公式】アドバイザリ（コミットは読んでいない） |
| タグの確かめ | v1.5.2・v1.5.3 は a6bd3b44 を含まない。v1.5.4 は含む | 【観測】GitHub の比較の API |

**どこで使われるか**【公式】: tmpfs のマウントに `tmpcopyup` を付けたときだけ。Podman（`--tmpfs` の既定など）、CRI-O（systemd のコンテナ、`read_only = true`）、Buildah（指定したとき）。**Docker、containerd、nerdctl、BuildKit は使わない**。

## 3. 対象のリポジトリ

- https://github.com/opencontainers/runc
- 読んだもの: v1.5.2（r02 で取った）の `libcontainer/rootfs_linux.go`、修正の 2 つのコミット（release-1.5）の差分。差分は、消された vendor の `fileutils` の中身も含む

## 4. 原因のファイル・関数

| 場所 | 役割 |
|---|---|
| `libcontainer/rootfs_linux.go:436` `doTmpfsCopyUp`（v1.5.2） | ホストの `/tmp` に一時の tmpfs を作り、マウント先の今の中身を写してから、`MS_MOVE` でコンテナのマウント先に動かす |
| vendor `github.com/mrunalp/fileutils` の `CopyDirectory`・`CopyFile` | 写す処理。`filepath.Walk` で経路の名前をたどる |
| `rootfs_linux.go:1449` `reopenAfterMount` | マウントした後、マウント先を経路の名前で開き直す（1 つ目の修正の対象） |

## 5. 本来の正しい動作

- `tmpcopyup` は、「マウント先の今の中身を、新しい tmpfs に写してから、そこに tmpfs を被せる」機能。写す元は、コンテナのファイルシステムの中だけ。
- runc はホストの root で動くが、コンテナの設定によって、ホストのファイルを読んだり書いたりしてはいけない。

## 6. 修正の前のコードの解説

`doTmpfsCopyUp`（v1.5.2）【観測】:

| 行 | 何をするか |
|---|---|
| 438 | `prepareTmp("/tmp")`: ホストの `/tmp` に作業場所 |
| 443 | `os.MkdirTemp(tmpdir, "runctmpdir")` |
| 467 | `hostMount.mountPropagate(…)`: その一時ディレクトリに tmpfs をマウント |
| 479〜483 | マウント先を fd の経路（`/proc/self/fd/N`）にして、`fileutils.CopyDirectory(dstFd+"/", tmpDir)`。コメント:「最後に "/" を付けて、symlink 自身ではなく、その先を写させる」 |
| 487 | `mountViaFds(tmpDir, …, unix.MS_MOVE, …)`: 写した tmpfs を、コンテナのマウント先へ動かす |

消された `CopyDirectory`・`CopyFile`（vendor）【観測（修正の差分の削除の行）】:

- `filepath.Walk(source, …)`: 経路の名前で、木を 1 つずつたどる。
- ディレクトリは `os.Mkdir(destPath)`・`os.Lchown`・`os.Chmod(destPath, …)`、ふつうのファイルは `os.Create` 系で作る。どれも**経路の名前で開き、symlink をたどる**。
- symlink は、`os.Readlink` して `os.Symlink` で作り直す。

**いつ動くか**【公式】: `pivot_root` の前、`/` がまだホストの root の間（r02 の `runc_init.md` 4 節の `prepareRootfs` の中）。

## 7. 根本の原因

**崩れた前提**: 「写している間、写す元（マウント先の中身）は変わらない」。

マウント先が、別のコンテナも書けるボリュームの中にあると、写している最中に、別のコンテナが中身を変えられます。アドバイザリの説明【公式】を、状態の順に並べると:

**ホストのファイルを読ませる**:

```
  runc（ホストの root、/ はホストの /）                 別のコンテナ（共有ボリュームを書ける）
  ───────────────────────────────────────────         ──────────────────────────────────────
  ① Walk: ボリューム/mnt/d はディレクトリ → 入る
                                                       ② d を、ホストの /etc を指す symlink に差し替える
  ③ d/… を名前でたどる → symlink をたどる
     → ホストの /etc の中身を、新しいコンテナの tmpfs に写す
  結果: 新しいコンテナから、ホストのファイルが読める（読むには、新しいコンテナにも入れる必要がある）
```

**ホストのファイルを書かせる**:

```
  ① ディレクトリの一覧に、ある名前 n が symlink として出る → 写す先（ホストの /tmp の tmpfs）に symlink n を作る
  ② 書き換えられている最中のディレクトリを読むと、同じ名前 n が、2 回目は「ふつうのファイル」として出る
  ③ ふつうのファイルとして、写す先の n を os.Create・os.Chmod で開く → ①で作った symlink をたどる
     → symlink の先（ホストの任意のファイル）を、コンテナの中身と mode で作る・上書きする
```

**マウントの設定の競合**（1 つ目の修正の対象）: `reopenAfterMount` は、マウントした後に、マウント先を名前で開き直して、設定（再帰の read-only など）を付けます。1469〜1476 行のコメント【観測】:「新しい handle が元と同じかは確かめられるが、攻撃者が別の経路に差し替えられる。最悪、後の設定を違う mount に付ける。これを競合なしに行うには、新しいマウントの API（`move_mount(2)`）に移るしかない」。**コードの作者が、競合を知ったうえで残していた**ことが分かります。

## 8. 状態の図

```
                          修正の前                                    修正の後
  ──────────────────────  ──────────────────────────────────────────  ──────────────────────────────────────────
  木のたどり方              filepath.Walk（名前）                        親の fd から openat(名前, O_PATH|O_NOFOLLOW)
  symlink                  たどる                                      たどらない（そのまま写す）
  写す先にファイルを作る     os.Create・os.Chmod（名前、たどる）            openat(O_CREAT|O_EXCL|O_NOFOLLOW)、fchmod（fd）
  同じ名前が 2 回出る        2 回目が 1 回目の symlink をたどる             O_EXCL で誤りになる
  写す先（ホストの /tmp）    名前で探す                                   tmpfs の root の fd だけを使う
  マウントの後の設定         名前で開き直す（reopenAfterMount）            マウント自体の handle（open_tree など）
```

## 9. 修正のコミットと差分

release-1.5 の 2 つ（本流は 2c3b7c39 と a29367bb。この順で一緒に持ち込む必要がある【公式】）:

| コミット | 題 | 中身 |
|---|---|---|
| 710aeefb | libct: do not look up the mountpoint path after mount | マウントの後に、マウント先を名前で探さない。`mountAndOpen`・`openMountOver` を足し、ファイルの bind には `open_tree(2)`・`move_mount(2)` を使う（Linux 5.2 以降。無ければ従来の方法） |
| a6bd3b44 | tmpcopyup: copy the mountpoint via fds, drop fileutils | `copyDir`・`copyDirEntry`・`fchownFchmod` を足し、vendor の `fileutils` を消す。テスト `TestCopyDir`・`TestCopyDirDestinationSymlink` |

【観測】2 つのコミットの説明には「Assisted-by: Claude Opus 5.5」、a6bd3b44 には「Based on code generated by Anthropic's OSS Scanner」とあります。

## 10. 修正の後のコードの解説

`copyDirEntry`（a6bd3b44）のコメント【観測】:

- 「写す元はコンテナのもので、写している間に書き換えられうる。そのため、経路は解決しない。エントリーは、親のディレクトリの handle からの名前だけで探し、symlink ならたどらない。写す先に既にある物は、開かない・置き換えない。そのため、書き換えられたディレクトリが同じ名前を 2 回出したら、誤りになる」
- 最初に、写す元の handle を `openat(親, 名前, O_PATH|O_NOFOLLOW)` で得る。コメント:「型を確かめた inode を写す。その名前が後で何を指すようになっても」。
- 種類ごとに:
  - ディレクトリ: `mkdirat` → `openat(O_DIRECTORY|O_NOFOLLOW)` → `fchown`・`fchmod`（fd）
  - ふつうのファイル: `openat(O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW)` → 中身を写す → `fchown`・`fchmod`
  - symlink: `readlinkat` → `symlinkat` → `fchownat(AT_SYMLINK_NOFOLLOW)`
  - デバイス・FIFO・ソケット: `mknodat` → `O_PATH` で開いて `fchownat(AT_EMPTY_PATH)`（開くと止まる・副作用があるので、中身は開かない）
- 写す先の一時の tmpfs も、名前（ホストの `/tmp` の経路）で探さず、マウントの handle だけを使う（コメント:「ホストの /tmp は、ほかのコンテナが書けるかもしれない」）。
- コミットの説明: 写す元のディレクトリを開いたまま下りるので、写せる木の深さは `RLIMIT_NOFILE`（開ける fd の数）で制限される。FIFO とソケットは、断らずに写すようになった。

## 11. 修正で問題が消える理由

- **読ませる経路**（7 節の ② の差し替え）: `d` を開くのは `openat(…, O_NOFOLLOW)` なので、symlink に差し替えられていれば、ディレクトリとしては開かず、symlink のまま写すだけです。ホストの `/etc` には入りません。
- **書かせる経路**（同じ名前が 2 回）: 2 回目のふつうのファイルは `O_CREAT|O_EXCL|O_NOFOLLOW` で作るので、1 回目の symlink が既にあれば `EEXIST` で失敗します。symlink の先には書きません。アドバイザリによると、失敗しても、2 つ目のコンテナが起動できないだけです。

## 12. 回帰テストの内容

`libcontainer/rootfs_linux_test.go`（a6bd3b44 で追加）【観測（差分を読んだ）】:

| テスト | 確かめること |
|---|---|
| `TestCopyDir` | 種類・持ち主・mode を保って写す。mode は umask に左右されないよう明示する。symlink はそのまま写し、決してたどらない |
| `TestCopyDirDestinationSymlink` | 写す先に先に symlink を置いておくと、写しが誤りになる（コメント:「書き換えられている最中のディレクトリは、同じ名前を、1 回目は symlink、2 回目は別の種類で返しうる。それを、先に写す先に symlink を置いて真似する」） |

- 競合そのものは起こさず、**競合が作る状態**（写す先に既に symlink がある）を直接作って確かめています。docker cp の件のテスト（入れ替えを続けて競合を起こしやすくする）と、方法が違います。
- 単体テストなので、毎回同じ結果になります。

## 13. 同じ種類を防ぐ設計・実装の方法

- **信用しない側が書ける木を、名前でたどらない**: `filepath.Walk`・`os.Create`・`os.Chmod` などの便利な関数は、名前で開き、symlink をたどります。`openat(dirfd, name, O_NOFOLLOW)` で 1 段ずつ開き、fd の関数（`fchmod`・`fchown`・`mkdirat`）だけを使います。
- **作る側は `O_EXCL`**: 既にある物を開かないことで、差し替えられた symlink をたどりません（v00 の curl の件の `-J` も、`O_EXCL` で「上書きしない」を守っていました）。
- **新しいマウントの API**: `open_tree(2)`・`move_mount(2)` は、マウントを fd として扱えます。マウントした後に、名前で探し直す必要がなくなります。
- **既知の競合のコメントを放置しない**: `reopenAfterMount` のコメントは、競合を知っていて、新しい API に移るのが正しいと書いていました。
- **外部のライブラリの性質を確かめる**: `fileutils.CopyDirectory` は、信用しない木を写すための関数ではありませんでした。

## 14. 既存の低レイヤーの学習との関係

| 学んだこと | 課題 | この件での役割 |
|---|---|---|
| runc の rootfs の用意、`pivot_root` の前はホストの `/` | r02 の `runc_init.md` | tmpcopyup が動く時点 |
| `openat`・`O_NOFOLLOW`・`O_EXCL`・`fchmod` | p07、v00 | 修正の中心 |
| ディレクトリの読み（`getdents`）と、書き換えの並行 | p21（xv6 のファイルシステム） | 「同じ名前が 2 回出る」がありうる理由 |
| `RLIMIT_NOFILE` | p26（多数の fd） | 修正の後の制限 |

## 確かめていないこと

- 問題を入れたコミット c7406f707524 の中身。
- 1 つ目の修正（710aeefb）の、`openMountOver` が頼る「lookup の root での `..` は同じディレクトリに留まり、そこにマウントされた物に入る」の振る舞い（コメントを読んだだけ）。
- crun の似た問題（CVE-2026-133553）。
- 「書き換えられている最中のディレクトリを読むと、同じ名前が 2 回返りうる」ことの、カーネルとファイルシステムの側の根拠（アドバイザリとテストのコメントによる）。
