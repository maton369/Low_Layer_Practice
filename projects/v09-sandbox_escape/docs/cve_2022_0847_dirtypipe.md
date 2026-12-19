# CVE-2022-0847: Dirty Pipe（Linux）

パイプの buffer の `flags` が初期化されず、権限のない利用者が、読み取り専用のファイルのページキャッシュを書き換えられた件です。r01 の `read.md`（ページキャッシュ）と、v04 の Dirty COW の続きです。v00 の雛形の 14 項目で書きます。

確かめた日: 2026-12-19。

## 読む順番

```
  0 docs/escape_basics.md
  1 この資料
  2 修正: 9d2231c5d74e13b2a0546fee6737ee4446017903（lib/iov_iter.c、2 行）
  3 修正の前: v5.16 の fs/pipe.c（pipe_write）と lib/iov_iter.c（copy_page_to_iter_pipe・push_pipe）
  4 危険になった変更: f6dd975583bd「pipe: merge anon_pipe_buf*_ops」（v5.8）
  前提: r01 の docs/read.md、v04 の docs/cve_2016_5195_dirtycow.md、p07（パイプ）
```

## 1. CVE の番号と公式の情報

| 項目 | 値 | 種類 |
|---|---|---|
| 番号 | CVE-2022-0847 | 【公式】 |
| CVE の記録 | `https://cveawg.mitre.org/api/cve/CVE-2022-0847`（割り当て: redhat、2022-03-07 公開） | 【観測】API で取得した |
| 記録の説明 | 「新しい pipe buffer の構造体の `flags` が、`copy_page_to_iter_pipe` と `push_pipe` で初期化されず、古い値を持ちうる。権限のないローカルの利用者が、読み取り専用のファイルのページキャッシュのページに書き、権限を上げられる」 | 【公式】記録の要約 |
| 記録の参照 | Red Hat の bugzilla、発見者の説明（dirtypipe.cm4all.com）、各ベンダーの告知、攻撃用のコードの配布先 | 【観測】URL を見ただけ（中身は開いていない） |

Linux の開発者の公式のアドバイザリは無いので、v04 の Dirty COW と同じく、CVE の記録と修正のコミットを一次情報にしました。

## 2. 報告日・影響する版・修正した版

| 項目 | 値 | 種類 |
|---|---|---|
| 修正のコミットの日付 | 2022-02-21（Max Kellermann。Al Viro が取り込んだ） | 【観測】コミット |
| 本流で修正が入ったタグ | v5.17-rc6（v5.17-rc5 は含まない） | 【観測】GitHub の比較の API |
| 初期化漏れが入った変更 | 241699cd72a8「new iov_iter flavour: pipe-backed」（修正のコミットの「Fixes:」） | 【公式】コミットの説明 |
| ページキャッシュへの書き込みにつながるようになった変更 | f6dd975583bd「pipe: merge anon_pipe_buf*_ops」。本流は v5.8 から | 【観測】コミットとタグ。【推測】これが「危険になった時点」というのは、コードからの判断 |
| 安定版の修正 | — | 【未確認】 |

## 3. 対象のリポジトリ

- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git
- 読んだもの: 修正 9d2231c5、v5.16 の `fs/pipe.c` と `lib/iov_iter.c`、f6dd9755、v7.3 の `fs/pipe.c` と `lib/iov_iter.c`

## 4. 原因のファイル・関数

| 場所（v5.16） | 役割 |
|---|---|
| `lib/iov_iter.c:384` `copy_page_to_iter_pipe` | ファイルの中身をパイプに渡す（`splice`）とき、ページキャッシュのページを、写さずにパイプの buffer に入れる。418〜422 行で `ops`・`page`・`offset`・`len` を設定するが、`flags` を設定しない |
| `lib/iov_iter.c:547` `push_pipe` | 同じく、新しい buffer を作るが `flags` を設定しない |
| `fs/pipe.c:414` `pipe_write` | パイプに書く。460 行: 最後の buffer に `PIPE_BUF_FLAG_CAN_MERGE` があれば、そのページに追記する（466 行 `copy_page_from_iter(buf->page, offset, chars, from)`）。527 行: ふつうに作った buffer には、この印を付ける |

**パイプの buffer は輪（ring）**: `pipe->bufs[head & mask]` の枠を、使い終わったら使い回します。枠の欄は、前に使ったときの値が残っています。

## 5. 本来の正しい動作

- `splice` でパイプに入ったページキャッシュのページは、読むためだけのもの。パイプへの `write` は、そのページに追記してはいけない（新しいページを使う）。
- 書き込み権限の無いファイルの中身（ページキャッシュも含む）は、どんな経路でも変わらない。

## 6. 修正の前のコードの解説

```
pipe_write（fs/pipe.c、v5.16、簡略化）:
    最後の buffer = bufs[head - 1]
    if 書く量が 1 ページ未満の端数 and パイプが空でない:
        if 最後の buffer.flags に CAN_MERGE and 空きに収まる:          // 460 行
            最後の buffer.page に追記する                              // 466 行
    残りは、新しいページを割り当てて、新しい buffer に入れる
        新しい buffer.flags = CAN_MERGE（packet のパイプでなければ）    // 527 行

copy_page_to_iter_pipe（lib/iov_iter.c、v5.16、splice の中から）:
    buf = bufs[head]（使い回す枠）
    buf.ops = page_cache_pipe_buf_ops                                   // 418 行
    buf.page = ページキャッシュのページ（参照を足す）                    // 419〜420 行
    buf.offset, buf.len = …                                             // 421〜422 行
    （buf.flags は、そのまま）                                          // ← 誤り
```

【簡略化】`splice(ファイル → パイプ)` は、ファイルシステムの読み込み（r01 の `filemap_read`）を、パイプ向けの iov_iter で呼び、`copy_page_to_iter` が `copy_page_to_iter_pipe` を呼びます（この経路のコードは、v5.16 の `fs/splice.c` を読んでいない）。

## 7. 根本の原因

**崩れた前提**: 「新しく使う buffer の枠の欄は、全部、今の用途の値になっている」。

**問題の経路**（状態の順。攻撃の手順ではありません）:

```
  パイプの枠 k の状態                        起きたこと
  ────────────────────────────────────────  ────────────────────────────────────────────────
  page = 匿名のページ、flags = CAN_MERGE     ① ふつうの write で枠 k を使う（527 行で印が付く）
  （枠 k は空。flags は残る）                ② read で読み切る
  page = 読み取り専用のファイルのページ       ③ splice でファイルの中身を枠 k に入れる
       （ページキャッシュ）                     → flags を消さないので CAN_MERGE のまま
  flags = CAN_MERGE（古い値）
                                             ④ 1 ページ未満の write
                                                → 460 行: CAN_MERGE がある → 追記してよい
                                                → 466 行: ページキャッシュのページに書く
  結果: そのファイルを読むと、書いた中身が見える（ディスクには書かれないが、キャッシュにある間は全員に見える）
```

**なぜ v5.8 から危険になったか**【観測（f6dd9755 の差分）】:

- それより前は、追記してよいかを `pipe_buf_can_merge(buf)` で決めていました。中身は `buf->ops == &anon_pipe_buf_ops`（ふつうのパイプの ops か）です。ページキャッシュの buffer は `page_cache_pipe_buf_ops` なので、追記されませんでした。
- f6dd9755 は、これを `buf->flags & PIPE_BUF_FLAG_CAN_MERGE` に変えました。説明:「ops の表は全部同じで、packet か merge しないかを表すためだけにある。packet には既に印があるので、merge にも印を足す」。
- そのため、2016 年からあった `flags` の初期化漏れ（ただ古い値が残るだけで無害だった）が、v5.8 から「ページキャッシュに書ける」誤りになりました【推測（コードからの判断）】。

## 8. 状態の図

```
  枠 k の欄    ① の後           ③ の後（修正の前）         ③ の後（修正の後）
  ──────────  ───────────────  ─────────────────────────  ─────────────────────────
  ops         anon_pipe_buf     page_cache_pipe_buf        page_cache_pipe_buf
  page        匿名のページ       ファイルのページ             ファイルのページ
  flags       CAN_MERGE         CAN_MERGE（残った）          0
  ④ の write  —                 そのページに追記する          新しいページに書く
```

## 9. 修正のコミットと差分

9d2231c5「lib/iov_iter: initialize "flags" in new pipe_buffer」（Max Kellermann、`lib/iov_iter.c` に 2 行）:

```c
 	buf->ops = &page_cache_pipe_buf_ops;
+	buf->flags = 0;
 	get_page(page);
 …
 		buf->ops = &default_pipe_buf_ops;
+		buf->flags = 0;
 		buf->page = page;
```

## 10. 修正の後のコードの解説

`copy_page_to_iter_pipe` と `push_pipe` が、新しく使う枠の `flags` を 0 にします。ページキャッシュの buffer には `CAN_MERGE` が付かないので、`pipe_write` は追記しません。

## 11. 修正で問題が消える理由

7 節の ③ で `flags` が 0 になるので、④ の 460 行の条件が偽になり、`pipe_write` は新しいページを割り当てて書きます。ファイルのページには触りません。

## 12. 回帰テスト

修正のコミットには、テストがありません【観測】。

## 13. 同じ種類を防ぐ設計・実装の方法

- **使い回す構造体は、全部の欄を初期化する**: 「必要な欄だけ設定する」と、新しい欄が足されたとき（ここでは `flags` の意味が増えたとき）に漏れます。C なら、指示付きの初期化子（`*buf = (struct pipe_buffer){ .ops = …, .page = … }`）で、残りを 0 にできます。
- **意味を変えるリファクタリングでは、その欄を設定する全部の場所を確かめる**: f6dd9755 は、「追記してよいか」の判断を、ops から flags に移しました。flags を設定しない場所（ここでは iov_iter の 2 か所）が、新しい意味の下では誤りになりました。
- **性能のための共有には、所有権の印を**: splice は、写さずにページを共有するための仕組みです。共有したページに書いてよいかは、「誰の物か」で判断する必要があります（v04 の Dirty COW の 2022 年の `PageAnonExclusive` と同じ考え方）。
- 【観測】v7.3 には、`copy_page_to_iter_pipe` がもうありません（パイプ向けの iov_iter の仕組みが無くなった）。`PIPE_BUF_FLAG_CAN_MERGE` は、`pipe_write` の 558 行・615 行で今も使われています。

## 14. 既存の低レイヤーの学習との関係

| 学んだこと | 課題 | この件での役割 |
|---|---|---|
| ページキャッシュ、`filemap_read` | r01 の `read.md` | 書き換えられた物。splice は、そのページを写さずに使う |
| パイプのリングバッファ | p07・p08 | 枠の使い回しで、古い値が残る |
| 読み取り専用のファイルのページを書き換える | v04 の Dirty COW | 結果は同じ。原因は COW の競合ではなく、初期化漏れ |
| C の構造体の初期化 | p01〜p06 | 欄を設定し忘れると、前の値が残る |

## 確かめていないこと

- v5.8 より前が、本当に悪用できなかったか（ops で判断していたことは確かめたが、ほかの経路は調べていない）。
- 安定版の修正のコミット。
- splice から `copy_page_to_iter_pipe` までの経路（`fs/splice.c` を読んでいない）。
- 発見者の説明（dirtypipe.cm4all.com）の内容。
