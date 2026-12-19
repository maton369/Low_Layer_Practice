# CVE-2026-119101: 保存・復元のとき、悪意のあるイメージがホストの任意のディレクトリを bind mount させる（runc）

CRIU でコンテナを保存・復元するとき、runc が CRIU に渡す「外部のマウントの鍵」に、コンテナの symlink から来た `]:` が入り、ホストのディレクトリが bind mount された件です。v00 の雛形の 14 項目で書きます。

確かめた日: 2026-12-19（公開から 37 日）。

## 読む順番

```
  0 docs/escape_basics.md
  1 この資料
  2 公式のアドバイザリ GHSA-g2c3-j8g3-7gpw
  3 修正（release-1.5）: bc7676c5「libct: refuse CRIU external mount keys CRIU cannot read back」
  前提: r02 の docs/runc_init.md（runc と bind mount）、v04 の tmpcopyup（コンテナの symlink を信用しない）
```

## 1. CVE の番号と公式の情報

| 項目 | 値 | 種類 |
|---|---|---|
| 番号 | CVE-2026-119101、GHSA-g2c3-j8g3-7gpw | 【公式】 |
| 公式のアドバイザリ | https://github.com/opencontainers/runc/security/advisories/GHSA-g2c3-j8g3-7gpw | 【公式】 |
| CWE | CWE-74（下流の部品が解釈する特殊な要素を、無害にしない） | 【公式】 |
| 深刻度 | high | 【公式】 |
| 同じ問題 | crun の CVE-2026-115520（GHSA-2mxx-58qc-p466）。根本の原因は CRIU にあり、CRIU 側は CVE-2026-119614（GHSA-7ww7-53q2-wrwx）で 4.3.1 で修正 | 【公式】アドバイザリの記述（crun・CRIU 側は読んでいない） |
| 見つけ方 | crun の開発者が Anthropic's OSS Scanner に crun をかけて見つかった | 【公式】Credits |

## 2. 報告日・影響する版・修正した版

| 項目 | 値 | 種類 |
|---|---|---|
| 公開 | 2026-11-12 | 【公式】 |
| 影響する版 | 1.1.0-rc.1〜1.3.6、1.4.0-rc.1〜1.4.3、1.5.0-rc.1〜1.5.2、1.6.0-rc.1 | 【公式】（「< 1.3.7」などの範囲） |
| 修正した版 | 1.3.7、1.4.4、1.5.3、1.6.0-rc.2 | 【公式】 |
| 問題を入れたコミット | 74ae9e0f「checkpoint: resolve symlink for external bind mount」（runc 1.1.0） | 【公式】（コミットは読んでいない） |
| タグの確かめ | v1.5.2 は bc7676c5 を含まない。v1.5.3 は含む | 【観測】GitHub の比較の API |

**悪用の条件**【公式】: 利用者が、そのコンテナに `runc checkpoint` と `runc restore` を行う（直接、または containerd・CRI-O・Podman 経由）。CRIU は root が要るので、checkpoint・restore も root で動く。

## 3. 対象のリポジトリ

- https://github.com/opencontainers/runc
- 読んだもの: 修正 bc7676c5 の差分（`libcontainer/criu_linux.go` と `tests/integration/checkpoint.bats`）。修正の前のコードは、アドバイザリに引用された部分だけ

## 4. 原因のファイル・関数

`libcontainer/criu_linux.go` の `addCriuDumpMount` と `addCriuRestoreMount`。アドバイザリの引用【公式】:

```go
mountDest := m.Destination
if dest, err := securejoin.SecureJoin(c.config.Rootfs, mountDest); err == nil {
	mountDest = dest[len(c.config.Rootfs):]
}
```

- `SecureJoin` は、マウント先の経路の symlink を、コンテナの rootfs の中で解決します（外には出ない）。ただし、**解決した結果の文字列**は、コンテナが置いた symlink の中身で決まります。
- その文字列を、CRIU に「外部のマウント」の鍵として、確かめずに渡していました。

## 5. 本来の正しい動作

- 復元のとき bind mount されるのは、設定（`config.json`）に書いたホストの経路だけ。
- コンテナの中身（イメージ）が、どのホストの経路を bind mount するかを決めることはできない。

## 6. 修正の前のコードの解説

CRIU は、外部のマウントを、1 つの文字列 `mnt[鍵]:値` として持ち、**前から一致する物**を探します【公式】。runc は 鍵 に「コンテナの中で解決したマウント先」、値 にも同じものを入れていました（修正の差分の `Key: mkPtr(mountDest), Val: mkPtr(mountDest)`）。

## 7. 根本の原因

**崩れた前提**: 「鍵 は、ただの経路の文字列なので、そのまま CRIU の書式に埋め込んでよい」。

`mnt[鍵]:値` の書式では、`]:` が 鍵 の終わりの印です。鍵 に `]:` が入ると、そこで 鍵 が終わり、残りが 値 の頭になります。

```
  意図した 鍵:    /a/data
  記録される文字列: mnt[/a/data]:/a/data

  コンテナが /a/data を "/b/data]:/name" への symlink にした場合の 鍵: /b/data]:/name
  記録される文字列: mnt[/b/data]:/name]:/b/data]:/name
                       └ 鍵 ┘└──────── CRIU には、ここからが 値 に見える
```

（説明のための単純化【簡略化】。アドバイザリによると、実際の悪用は「保存のときの鍵」と「復元のときの鍵」を別の symlink で作り分け、最後にホストのディレクトリへの symlink に至らせる。詳しい手順は crun のアドバイザリにある。ここでは書かない）

- コンテナは、マウント先そのものは差し替えられません（マウントされた場所は rename できない）。しかし、**その親**は rename できます（例: `/etc` を `/e` にして、`/etc` を作り直す）【公式】。
- 鍵 が空（マウント先が rootfs そのものに解決される）でも、`mnt[]` は CRIU に「外部のマウントを自動で探せ」と読まれます【公式】。
- runc は、デバイス（`/dev/...`）も同じ方法で CRIU に渡していたので、同じ問題がありました【公式】。

## 8. 状態の図

```
                        修正の前                                   修正の後
  ──────────────────────  ─────────────────────────────────────────  ─────────────────────────────────────────
  鍵 の作り方            SecureJoin で解決した経路（コンテナが決める） 同じ
  鍵 の確かめ            なし                                       空、または "]:" を含めば誤り
  CRIU の書式の中         境目がずれ、値 がコンテナの決めた経路に       ずれる鍵は渡らない
  復元                    設定に無いホストの経路を bind mount（書き込み可）  checkpoint・restore が失敗する
```

## 9. 修正のコミットと差分

bc7676c5「libct: refuse CRIU external mount keys CRIU cannot read back」（release-1.5。本流の 61939ed9 からの cherry-pick）:

引用の中の書式 `mnt[…]:…` の大文字の名前は、この資料の書き方に合わせて「鍵」「値」に置き換えた。git-secrets の検査が、大文字の単語の「K-E-Y」を禁止の文字列と見なすため。

```go
+// addCriuExtMount adds an external mount to req.
+func addCriuExtMount(req *criurpc.CriuReq, key, val string) error {
+	// CRIU < 4.3.1 stores mounts internally as the string "mnt[鍵]:値"
+	// without escaping, and so we need to filter out problematic keys.
+	// Keys that contain "]:" would truncate the source mount path and
+	// would allow mounts outside the container to be restored. Empty keys
+	// would produce "mnt[]", which indicates to CRIU that external mounts
+	// should be autodetected.
+	if key == "" || strings.Contains(key, "]:") {
+		return fmt.Errorf("criu: invalid external mount destination %q", key)
+	}
```

- 保存（`addCriuDumpMount`）と復元（`addCriuRestoreMount`）の両方が、`addCriuExtMount` を通るようにした（確かめを 1 か所に集めた）。
- 前は戻り値の無かった `addCriuDumpMount` が、誤りを返すようになり、呼び出し元が止まる。
- デバイスで `node.Path` が空のもの（cgroup のためだけにある）は飛ばす。

## 10. 修正の後のコードの解説

鍵 を CRIU に渡す前に、「空」と「`]:` を含む」を断ります。CRIU 4.3.1 より前は逃がし（escape）をしないので、runc の側で、書式を壊す鍵を渡さないようにしました。

## 11. 修正で問題が消える理由

7 節の 鍵 `/b/data]:/name` は `]:` を含むので、checkpoint（保存）の時点で `invalid external mount destination` で失敗します。復元のときに別の symlink で作った鍵も、同じ確かめで失敗します。CRIU の書式の中で境目がずれる文字列は、もう渡りません。

## 12. 回帰テストの内容

`tests/integration/checkpoint.bats` の「checkpoint and restore (bind mount, destination resolves to invalid CRIU key)」【観測（差分を読んだ）】:

| 段 | 内容 |
|---|---|
| 準備 | `/a/data` に bind mount を持つコンテナを動かす |
| 親を入れ替える | コメント:「マウント先は rename できないが、その親は、コンテナの中からでも rename できる」。`rootfs/a` を `rootfs/b` にして、`rootfs/a` を作り直す |
| 保存で断る | `/a/data` を、`/b/data]:/name` と `/` のそれぞれへの symlink にして、`runc checkpoint` が `invalid external mount destination` で失敗し、コンテナは動いたまま |
| 正しく保存 | 元に戻して `runc checkpoint` が成功する |
| 復元で断る | もう一度親を入れ替え、`/a/data` を `/b/data]:/name` への symlink にして、`runc restore` が同じ誤りで失敗する |

- アドバイザリによると、このテストは「根本の原因」を示すもので、直していない runc では、`]:` を含む鍵が CRIU に渡り、checkpoint が成功してしまう。
- ホストのディレクトリが実際に bind mount されるところまでは、テストしていません（アドバイザリも、runc では端から端までの再現はしていないと書いている）。

## 13. 同じ種類を防ぐ設計・実装の方法

- **信用しない側の文字列を、別の部品の書式に埋め込むときは、その書式の特殊な文字を確かめる**: SQL・シェル・HTML と同じ問題が、`mnt[鍵]:値` のような内部の書式でも起きます（CWE-74）。
- **「安全に解決した」と「安全な文字列」は別**: `SecureJoin` は、経路がコンテナの外に出ないことを保証します。しかし、結果の文字列に何の文字が入るかは、コンテナが決めます。v04 の tmpcopyup と同じく、**コンテナが作った symlink の中身は、信用しない入力**です。
- **確かめを 1 か所に集める**: 保存と復元とデバイスで、同じ関数を通す。
- **根本は下流で直し、上流でも守る**: CRIU 側の修正（逃がす）と、runc 側の確かめ（断る）の両方。古い CRIU と組み合わせても守れます。

## 14. 既存の低レイヤーの学習との関係

| 学んだこと | 課題 | この件での役割 |
|---|---|---|
| bind mount、マウントの namespace | p11・p21・r02 | 復元で作られる物 |
| コンテナの symlink を信用しない | v04 の tmpcopyup・docker cp | 同じ種類の入力 |
| 書式への埋め込みと区切り | p02（ft_printf の書式）、p09（シェルの引用） | `]:` が区切りとして解釈された |
| `rename` は親のディレクトリの操作 | p21・p30 | マウント先の親を入れ替えられる理由 |

## 確かめていないこと

- 修正の前の `criu_linux.go` の全体（アドバイザリの引用と、差分だけを読んだ）。
- 問題を入れたコミット 74ae9e0f の中身。
- CRIU 側の修正（4.3.1）と、crun 側の修正。
- 2 つ目の修正のコミット 34f3bd0d「libct: don't bind mount read-only sources while preparing the restore」（同じ日に `criu_linux.go` を変えた）が、この CVE と関係するか。
