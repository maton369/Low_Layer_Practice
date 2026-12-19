# CVE-2024-21626: runc の中で漏れた fd で、作業ディレクトリがホストの中になる

runc が開いたホストの `/sys/fs/cgroup` の fd が `runc init` に漏れ、コンテナのプロセスの作業ディレクトリをホストのファイルシステムにできた件です。r02 の `runc_init.md`（`runc init` に渡す fd）の続きです。v00 の雛形の 14 項目で書きます。

確かめた日: 2026-12-19。

## 読む順番

```
  0 docs/escape_basics.md
  1 この資料
  2 公式のアドバイザリ GHSA-xr7r-f8xq-vfvv（4 つの攻撃と、4 種類の修正）
  3 修正: runc 1.1.12 の合流のコミット a9833ff3 と、その中の 7 つのコミット
  4 今の守り: runc 1.5.2 の init_linux.go・container_linux.go・standard_init_linux.go
  前提: r02 の docs/runc_init.md、p07（fd の継承）
```

## 1. CVE の番号と公式の情報

| 項目 | 値 | 種類 |
|---|---|---|
| 番号 | CVE-2024-21626、GHSA-xr7r-f8xq-vfvv | 【公式】 |
| 公式のアドバイザリ | https://github.com/opencontainers/runc/security/advisories/GHSA-xr7r-f8xq-vfvv | 【公式】 |
| CWE | CWE-403（fd を、別の権限の領域に漏らす） | 【公式】 |
| 深刻度 | high（攻撃の形ごとに CVSS が違う。攻撃 1 は 8.2、攻撃 2 は 7.2） | 【公式】 |

## 2. 報告日・影響する版・修正した版

| 項目 | 値 | 種類 |
|---|---|---|
| 公開 | 2024-01-31 | 【公式】 |
| 影響する版 | v1.0.0-rc93〜1.1.11（漏れは v1.0.0-rc93 で入った） | 【公式】 |
| 修正した版 | 1.1.12 | 【公式】 |
| タグの確かめ | v1.1.11 は 0994249a（cwd の確かめ）を含まない。v1.1.12 は含む | 【観測】GitHub の比較の API |

## 3. 対象のリポジトリ

- https://github.com/opencontainers/runc
- 読んだもの: 7 つの修正のコミットの差分、runc 1.5.2（r02 で取った。今の守りの確かめ）

## 4. 原因のファイル・関数

アドバイザリと修正のコミットから【公式】:

| 場所 | 誤り |
|---|---|
| `libcontainer/cgroups/file.go` の cgroup のディレクトリの fd（`cgroupFd`） | `/sys/fs/cgroup` を `O_DIRECTORY | O_PATH` で開き、`O_CLOEXEC` を付けていない（b6633f48 の差分）。そのため、`runc init` を起動するときに引き継がれる |
| `libcontainer/init_linux.go` の作業ディレクトリの設定 | `chdir` の後に、作業ディレクトリがコンテナの中かを確かめていない |
| `runc init` の `execve` の直前 | 内部の fd を閉じていない |

## 5. 本来の正しい動作

- `runc init` に引き継ぐ fd は、r02 で見た、意図して渡すもの（INITPIPE・SYNCPIPE・LOGPIPE・FIFOFD など）だけ。
- コンテナのプロセスの作業ディレクトリは、コンテナのマウントの namespace の root の中。
- コンテナのコマンドに置き換わるとき（`execve`）、runc の内部の fd は残らない。

## 6. 修正の前のコードの解説

r02 の流れに当てはめると:

```
  runc create（ホストの root）
    cgroup の操作のために /sys/fs/cgroup を開く（O_CLOEXEC なし）   ← fd 7 など【例】
    runc init を起動（fork + execve）→ O_CLOEXEC の無い fd は、そのまま子に引き継がれる
  runc init（コンテナの namespace に入り、pivot_root した後）
    fd 7 は、まだホストの /sys/fs/cgroup を指している（名前ではなく、ディレクトリそのものへの参照）
    process.cwd に chdir する
    execve(コンテナのコマンド)
```

## 7. 根本の原因

**崩れた前提**（0994249a の説明）: 「もうコンテナの namespace に入り、`pivot_root` もしたので、`chdir` でコンテナの外に出る方法は無い」。

実際には、ホストのディレクトリを指す fd が残っていれば、`/proc/self/fd/7/` を経由して、そのディレクトリに `chdir` できます。`/proc/self/fd/N` は、名前ではなく fd の指す物そのものに解決される「魔法のリンク」だからです【簡略化】。

アドバイザリの攻撃の形（要約。手順ではありません）【公式】:

| 攻撃 | 何を使うか | 結果 |
|---|---|---|
| 1 | 悪意のあるイメージが、作業ディレクトリ（または、その途中の symlink）を `/proc/self/fd/7/` に向ける。利用者がそのイメージを動かす | コンテナの PID 1 の作業ディレクトリが、ホストのファイルシステムの中 |
| 2 | コンテナの中のプロセスが、管理者が `runc exec --cwd <経路>` を使うと知っていて、その経路を symlink にすり替える | exec されたプロセスの作業ディレクトリが、ホストの中。`/proc/<pid>/cwd` から、ホストのファイルに届く |
| 3a・3b | 1・2 の変形。`execve` の引数に魔法のリンクを渡す | ホストの実行ファイルを上書きできる |

- アドバイザリは、Docker や Kubernetes では「イメージを動かせる人なら誰でも、遠隔から」攻撃 1 ができうるので、重大と考えられる、と書いています。
- 0994249a の説明によると、runc 1.1 では `/sys/fs/cgroup` の fd がたまたま `runc init` に漏れていた。本流（main）では、たまたま別の fd に上書きされていた。

## 8. 状態の図

```
  runc init の fd の表（修正の前、1.1.11）【例】       修正の後（1.1.12 以降）
  ┌────┬──────────────────────────────┐           ┌────┬──────────────────────────────┐
  │ 0〜2│ stdio                         │           │ 0〜2│ stdio                         │
  │ 3〜6│ INITPIPE・SYNCPIPE など（意図） │           │ 3〜6│ INITPIPE・SYNCPIPE など（意図） │
  │ 7   │ ホストの /sys/fs/cgroup（漏れ）│           │ 7   │ （無い。O_CLOEXEC で閉じた）    │
  └────┴──────────────────────────────┘           └────┴──────────────────────────────┘
  chdir("/proc/self/fd/7/") → ホストの中           仮に漏れても、chdir の後の getcwd が ENOENT → 止める
                                                   execve の前に、内部の fd は全部閉じる
```

## 9. 修正のコミットと差分

runc 1.1.12 の合流のコミット a9833ff3 の中の 7 つ【公式（アドバイザリの一覧）、題は差分から】:

| コミット | 題 | 種類（アドバイザリの 4 つ） |
|---|---|---|
| 506552a8 | Fix File to Close | 漏れの元を塞ぐ（`*os.File` の閉じ忘れ） |
| b6633f48 | cgroup: plug leaks of /sys/fs/cgroup handle | 漏れの元を塞ぐ（`O_CLOEXEC` を足し、`*os.File` で持つ） |
| 0994249a | init: verify after chdir that cwd is inside the container | `chdir` の後の確かめ |
| fbe3eed1 | setns init: do explicit lookup of execve argument early | `execve` の前に fd を閉じる準備 |
| 284ba305 | init: close internal fds before execve | `execve` の直前に、内部の fd を閉じる |
| e9665f4d | init: don't special-case logrus fds | 同上 |
| 683ad2ff | libcontainer: mark all non-stdio fds O_CLOEXEC before spawning init | `runc init` を起動する前に、stdio 以外の全部に `O_CLOEXEC` |

要点の差分:

```go
// b6633f48（cgroups/file.go）
-			Flags: unix.O_DIRECTORY | unix.O_PATH,
+			Flags: unix.O_DIRECTORY | unix.O_PATH | unix.O_CLOEXEC,

// 0994249a（init_linux.go）
+func verifyCwd() error {
+	if wd, err := unix.Getwd(); errors.Is(err, unix.ENOENT) {
+		return errors.New("current working directory is outside of container mount namespace root -- possible container breakout detected")

// 683ad2ff（container_linux.go）
+	if err := utils.CloseExecFrom(3); err != nil {
```

## 10. 修正の後のコードの解説

- **`verifyCwd`**（0994249a のコメント）: Linux の `getcwd(2)` は、作業ディレクトリが今のマウントの namespace の root の外にあると、先頭に「(unreachable)」を付けて返す。glibc の `getcwd(3)` と Go の `Getwd()` は、それを見て `ENOENT` を返す。そこで、`chdir` の後に `unix.Getwd()` を呼び、`ENOENT` なら止める。`os.Getwd()` ではなく `unix.Getwd()` を使うのは、`os.Getwd()` が `$PWD` のために `stat(".")` を行い、コンテナのプロセスが読めない作業ディレクトリでは失敗しうるため。
- **`CloseExecFrom(3)`**（683ad2ff のコメント）: `runc init` を起動する前に、stdio 以外の全部の fd に `O_CLOEXEC` を付ける。意図して渡す fd は、Go のランタイムが `dup2` するときに `O_CLOEXEC` が外れるので、引き継がれる。

## 11. 修正で問題が消える理由

- 7 節の経路の入口（fd 7 の漏れ）が、`O_CLOEXEC`（b6633f48）と、起動の前の一括の `O_CLOEXEC`（683ad2ff）で、二重に塞がれます。
- 仮に別の fd が漏れても、`chdir` の後の `verifyCwd` が止めます（攻撃 1・2）。`execve` の前に内部の fd を閉じるので、`execve` の引数として使えません（攻撃 3a・3b）。
- アドバイザリの言葉では、確かめと閉じる処理は「fd が漏れた場合でも」攻撃を防ぐための守りです。**多層の守り**（defense in depth）です。

## 12. 回帰テスト

0994249a は、`libcontainer/integration/seccomp_test.go` を変えています【観測（差分のファイルの一覧）】。何を確かめるテストかは、読んでいません【未確認】。

## 13. 今の runc（1.5.2）に、守りは残っているか

【観測】r02 で取った runc 1.5.2 で:

| 守り | 場所 |
|---|---|
| `verifyCwd` | `libcontainer/init_linux.go:273`（定義）、358 行（呼び出し） |
| `runc init` の前の一括の `O_CLOEXEC` | `libcontainer/container_linux.go:347` `utils.CloseExecFrom(3)` |
| `execve` の前に内部の fd を閉じる | `libcontainer/standard_init_linux.go:300` `utils.UnsafeCloseFrom(…)`（r02 の `runc_init.md` 4 節の 303 行 `linux.Exec` の直前） |

**同じ種類を防ぐ設計・実装の方法**:

- **fd は既定で `O_CLOEXEC`**: 引き継ぎたい物だけ、明示して渡す（Go の `exec.Cmd.ExtraFiles` のように）。
- **境界を越える直前に、引き継ぐ物を一括で閉じる**: 個別の閉じ忘れを、まとめて塞ぐ（`close_range(2)` の `CLOSE_RANGE_CLOEXEC`。アドバイザリは、ほかのランタイムにもこれを勧めている）。
- **越えた後に、結果を確かめる**: `getcwd` のように、カーネルが「外にいる」ことを教えてくれる手段があれば使う。

## 14. 既存の低レイヤーの学習との関係

| 学んだこと | 課題 | この件での役割 |
|---|---|---|
| `runc init` に渡す fd と、環境変数での番号の受け渡し | r02 の `runc_init.md` | 漏れた fd が同じ道を通った |
| fd の継承と `O_CLOEXEC`、`fork`・`execve` | p07・p09 | 漏れの仕組み |
| `/proc/self/fd/N` | r02（runc の `goCreateMountSources`）、v04 の docker cp | 名前ではなく、物そのものに解決される |
| `pivot_root` | p11・r02 | 「名前で探せる範囲」だけを変える。開いた fd は変えない |

## 確かめていないこと

- 修正の前の 1.1.11 のソース（差分だけを読んだ）。
- 0994249a で変えたテストの中身。
- crun など、ほかのランタイムの状況（アドバイザリの「Other Runtimes」の節は、冒頭だけ読んだ）。
