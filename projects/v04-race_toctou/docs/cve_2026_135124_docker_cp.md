# CVE-2026-135124: docker cp の競合で、読み取り専用の bind mount に書ける（moby）

`docker cp` でコンテナにファイルを入れる間、コンテナの中のプロセスが、読み取り専用の bind mount を書き込み可能のままにできた件です。r02 で読んだ dockerd の続きです。v00 の雛形の 14 項目で書きます。

確かめた日: 2026-12-19（公開から 25 日）。

## 読む順番

```
  0 docs/race_basics.md
  1 この資料
  2 修正の前: moby docker-v29.9.2 の daemon/containerfs_linux.go の openContainerFS
  3 修正: 9841abe410a8（整理）→ e17039638ff3（本体）
  前提: r02 の docs/container_chain.md、p21（マウント）
```

## 1. CVE の番号と公式の情報

| 項目 | 値 | 種類 |
|---|---|---|
| 番号 | CVE-2026-135124、GHSA-vfmq-r373-x89f | 【公式】 |
| 公式のアドバイザリ | https://github.com/moby/moby/security/advisories/GHSA-vfmq-r373-x89f | 【公式】 |
| CWE | CWE-367（TOCTOU） | 【公式】 |
| 深刻度 | medium（CVSS 4.0 の 4.1、`AV:L/AC:L/AT:P/PR:L/UI:A/VC:N/VI:H/…`） | 【公式】 |
| 報告者 | Jaeyeong Lee | 【公式】 |

## 2. 報告日・影響する版・修正した版

| 項目 | 値 | 種類 |
|---|---|---|
| 公開 | 2026-11-24 | 【公式】 |
| 影響する版 | Docker Engine 29.10.1 より前 | 【公式】 |
| 修正した版 | 29.10.1 | 【公式】 |
| タグの確かめ | 29.9.2・29.10.0 は修正のコミット e17039638ff3 を含まない。29.10.1 は含む | 【観測】GitHub の比較の API |

**cherry-pick の確かめ**: e17039638ff3 の説明には「cherry picked from commit da498ae1…」とあります。本流のコミット da498ae1 は、29.10.1 のタグからはたどれません（diverged）【観測】。**ハッシュだけで「修正を含むか」を調べると、誤る例**です（v00 の `method.md` 3 節、`tools/in_release.sh` の patch-id）。

アドバイザリの「悪用の条件」【公式】:

- コンテナに、読み取り専用の bind mount が 1 つ以上ある。
- 動いているコンテナの中のプロセスが、その mount の行き先に至る経路を書き換えられる。
- 利用者か API のクライアントが、そのコンテナに `docker cp`（`PUT /containers/{id}/archive`）で書き込む。

影響しない: 読み取り専用の bind mount の無いコンテナ、止まっているコンテナ、コンテナから取り出す方向の `docker cp`。

## 3. 対象のリポジトリ

- https://github.com/moby/moby
- 読んだもの: docker-v29.9.2 の `daemon/containerfs_linux.go`（手元の Docker Desktop と同じ版）、修正の 2 つのコミット

## 4. 原因のファイル・関数

`daemon/containerfs_linux.go`（29.9.2）の `openContainerFS`（54 行〜）。`docker cp` は、コンテナのファイルシステムの「見え方」を作るために、私的なマウントの namespace の中で、コンテナのボリュームを bind mount し直します。

## 5. 本来の正しい動作

コンテナを作るときに読み取り専用と決めた bind mount は、`docker cp` の間も読み取り専用のまま。`docker cp` の書き込みは、その mount の後ろにあるホストのディレクトリに届かない。

## 6. 修正の前のコードの解説

`openContainerFS`（29.9.2）のボリュームごとの処理【観測（ソースを読んだ）】:

| 行 | 何をするか |
|---|---|
| 89 | `unshare.Go(unix.CLONE_NEWNS, …)`: 私的なマウントの namespace で動く |
| 95 | `os.OpenRoot(ctr.BaseFS)`: コンテナの root を、外に出られない形で開く |
| 149 | `root.OpenFile(relDest, unix.O_PATH, 0)`: マウント先を開き、fd を得る（コメント: 「解決した inode を fd で押さえる」） |
| 153 | `targetPath = "/proc/self/fd/<fd>"` |
| 160 | `mount.Mount(m.Source, targetPath, "", bindMode)`: **bind mount は fd の経路に行う**（安全） |
| 164 | `realPath, err := os.Readlink(targetPath)`: fd の経路を、**名前の経路に戻す** |
| 170 | `mount.Mount("", realPath, "", "ro,remount,bind")`: **読み取り専用にする remount は、名前の経路に行う** |
| 186 | `mount.MakeRPrivate(realPath)`: 伝播の設定も、名前の経路に |

155〜159 行のコメント: 「カーネルは、`/proc/self/fd` の経路への remount と伝播の変更を断る。最初の bind mount だけがその経路で動くので、それは TOCTOU の対策として fd の経路で行い、read-only の remount と伝播の変更は、実際の経路を解決して行う」。

**この形は、前の修正の名残**: 103〜108 行のコメントが、2026 年 5 月の docker cp の競合（GHSA-vp62-88p7-qqf5・GHSA-rg2x-37c3-w2rh、CVE-2026-41568・CVE-2026-42306）の対策に触れています。101 行に「TODO(vvoland): Refactor this after security release.」【観測】。fd で押さえる対策を入れたが、カーネルの制限のため、2 つ目以降の操作が名前に戻っていました。

## 7. 根本の原因

**崩れた前提**: 「`readlink` で得た `realPath` は、さっき bind mount した場所を指している」。

```
  時刻 →
  dockerd（私的な namespace の中）                        コンテナの中のプロセス
  ───────────────────────────────────────────────        ──────────────────────────────────────
  ① /vol/b/ro を fd で開く → bind mount（ホストの X）
  ② readlink → "/…/vol/b/ro"
                                                          ③ 祖先のディレクトリ /vol/a と /vol/b を入れ替える
                                                             （書き込みできるボリュームの中なら、ふつうの rename）
  ④ "…/vol/b/ro" に remount ro
     → 名前が指すのは、入れ替わった別の mount
  結果: ホストの X の bind mount は、書き込み可能のまま。docker cp の中身がそこに書かれる
```

（アドバイザリの説明と、回帰テストのコメントの組み立てを、状態の順に並べたもの。攻撃の手順ではありません）

- 確かめ（fd で正しい場所を押さえた）と使用（名前で remount）の間に、名前の指す物が変わった、TOCTOU です。
- 書かれる中身は、`docker cp` を実行した人の archive で、攻撃者は選べません。`docker cp` を始めることもできません（アドバイザリの Impact）。

## 8. 状態の図

```
                         修正の前                                   修正の後
  ─────────────────────  ────────────────────────────────────────  ────────────────────────────────────────
  bind mount の場所       コンテナの中の目的地（fd の経路）            dockerd の私的な一時ディレクトリの stub
  ro の remount の場所    名前の経路（入れ替えられうる）               同じ stub（コンテナから触れない）
  目的地に置く方法        —（最初から目的地）                          MS_MOVE で、fd の経路の目的地へ動かす
  入れ替えの影響          ro が別の mount にかかる                      ro は既に付いている。動かす先は fd で押さえてある
```

## 9. 修正のコミットと差分

2 つのコミットで直しました（29.x の枝。どちらも本流からの cherry-pick）:

| コミット | 本流 | 中身 |
|---|---|---|
| 9841abe410a8 | 29823e15 | 整理: 設定の確かめを `validateContainerFSMount`、read-only と伝播の設定を `applyContainerFSMountFlags` に分けた（動きは変えない） |
| e17039638ff3 | da498ae1 | 本体: 「daemon: Prepare docker cp mounts in a private staging directory」。`containerfs_linux.go` と、回帰テスト `integration/container/copy_linux_test.go` |

e17039638ff3 の要点:

```go
+	stageDir, err = os.MkdirTemp("", "docker-containerfs-")   // デーモンの私的な一時ディレクトリ
+	f, err := os.CreateTemp("", "docker-containerfs-")         // ファイルの bind 用の stub
 …
+	if err := mount.Mount(m.Source, stub, "", bindMode); err != nil {   // stub に bind
+	if err := applyContainerFSMountFlags(m, stub); err != nil {         // stub の上で ro・伝播を設定
 …
-	if err := mount.Mount(m.Source, targetPath, "", bindMode); err != nil {
-	realPath, err := os.Readlink(targetPath)
-	err = applyContainerFSMountFlags(m, realPath)
+	err = unix.Mount(stub, targetPath, "", unix.MS_MOVE, "")          // 設定済みの mount を目的地へ動かす
```

## 10. 修正の後のコードの解説

- bind mount と、read-only・伝播の設定を、**コンテナから見えない、デーモンの私的な一時ディレクトリの stub の上**で済ませます。
- 最後に、`MS_MOVE` で、設定済みの mount を目的地（fd の経路 `/proc/self/fd/<fd>`）へ動かします。カーネルは、`MS_MOVE` の目的地には fd の経路を受け付けます（修正がそう使っている）【推測: カーネル側の決まりは読んでいない】。
- 名前の経路を使う操作は、なくなりました。

## 11. 修正で問題が消える理由

7 節の ③ の入れ替えが、いつ起きても:

- ③ が ① より前: fd で開いた目的地は、入れ替えた後の場所に決まる。そこに、ro 済みの mount が動く。
- ③ が ① と移動の間: 目的地は fd で押さえてあるので、動かす先は変わらない。ro は stub の上で既に付いている。

どちらでも、ホストの X の bind mount は、読み取り専用で目的地に置かれます。

## 12. 回帰テストの内容

`integration/container/copy_linux_test.go` の `TestCopyToContainerKeepsBindMountReadOnly`【観測（差分を読んだ）】:

| 部分 | 内容 |
|---|---|
| 準備 | 書き込みできる bind mount の中に、祖先のディレクトリ `/vol/a` と `/vol/b` を作る。`/vol/b/ro` が読み取り専用の bind mount、`/vol/a/ro` がおとり |
| 競合を起こす | コンテナの中で、`/vol/a` と `/vol/b` を休まず入れ替え続ける |
| 確かめること | 先に、書き込みできる側への `docker cp` が成功することを確かめる（準備が壊れていないこと）。読み取り専用の側への `docker cp` は、毎回 `EROFS` か「無い」で失敗し、少なくとも 1 回は読み取り専用の mount に届く（`readOnly > 0`） |

- テストは、競合を必ず起こせるわけではありません。入れ替えを続けて、起きやすくするだけです。
- 「少なくとも 1 回は読み取り専用の mount に届いた」を確かめるのは、テストが「何も試さずに通る」ことを防ぐためです。

## 13. 同じ種類を防ぐ設計・実装の方法

- **安全な操作が一部の手段でしか使えないとき、名前に戻らない**: 今回、カーネルの制限で remount が fd の経路で使えなかったため、名前に戻ってしまいました。修正は、手段を変えました（私的な場所で準備して `MS_MOVE`）。
- **他人が触れない場所で準備し、最後に 1 回で置く**: ファイルの「一時ファイルに書いて `rename`」（p30）と同じ考え方です。
- **新しいマウントの API**: `open_tree(2)`・`mount_setattr(2)`・`move_mount(2)` は、fd に対して設定できます。runc の同じ種類の修正（`cve_2026_151720_runc_tmpcopyup.md`）は、これを使います。

## 14. 既存の低レイヤーの学習との関係

| 学んだこと | 課題 | この件での役割 |
|---|---|---|
| マウントの namespace、bind mount、伝播（shared・slave・private） | p11・p21・r02 | `docker cp` の私的な見え方の作り方 |
| `/proc/self/fd/N` と O_PATH | r02（runc の `goCreateMountSources`）、v00 | fd で場所を押さえる |
| `rename` で 1 回で入れ替える | p30 | `MS_MOVE` と同じ考え方 |

## 確かめていないこと

- 報告日（アドバイザリに時系列が無い）。
- 本流の da498ae1 が、どの版から入ったか。
- `MS_MOVE` の目的地に `/proc/self/fd` の経路が使え、remount には使えない、というカーネル側の決まり（修正のコードとコメントから読んだだけ）。
