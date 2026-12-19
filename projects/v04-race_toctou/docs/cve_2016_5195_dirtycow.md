# CVE-2016-5195: Dirty COW（Linux）

読み取り専用のファイルを、権限のない利用者が書き換えられた、カーネルの COW の競合です。r01 の `fork_cow.md` で読んだ `do_wp_page` と、`PageAnonExclusive` の続きです。v00 の雛形の 14 項目で書きます。

確かめた日: 2026-12-19。

## 読む順番

```
  0 docs/race_basics.md
  1 この資料
  2 修正: https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/commit/?id=19be0eaffa3ac7d8eb6784ad9bdbc7d67ed8e619
  3 修正の前: v4.8 の mm/gup.c（follow_page_pte・faultin_page・__get_user_pages）
  4 続き（2022 年の作り直し）: 5535be3099717646781ce1540cf725965d680e7b
  前提: r01 の docs/fork_cow.md
```

## 1. CVE の番号と公式の情報

| 項目 | 値 | 種類 |
|---|---|---|
| 番号 | CVE-2016-5195 | 【公式】 |
| CVE の記録 | `https://cveawg.mitre.org/api/cve/CVE-2016-5195`（2016-11-10 公開） | 【観測】API で取得した |
| 記録の説明 | 「mm/gup.c の競合。Linux 2.x から 4.x の 4.8.3 より前。COW の扱いの誤りで、読み取り専用のメモリのマッピングに書ける。2016 年 10 月に実際に悪用された」 | 【公式】記録の要約 |
| 記録の参照 | 修正のコミット 19be0eaf と、kernel.org の ChangeLog-4.8.3 | 【公式】 |

- 2016 年の時点では、Linux のカーネルの開発者による「アドバイザリ」の文書はありません。そのため、CVE の記録と、修正のコミット（コミットの説明が、事実上の説明）の 2 つを一次情報にしました。
- 【観測】記録の `assignerShortName` は「Chrome」でした。どの CNA が割り当てたかの経緯は、【未確認】です。

## 2. 報告日・影響する版・修正した版

| 項目 | 値 | 種類 |
|---|---|---|
| 修正のコミットの日付 | 2016-10-13（Linus Torvalds） | 【観測】コミット |
| 影響する版 | 2.x〜4.x の 4.8.3 より前 | 【公式】CVE の記録 |
| 本流で修正が入ったタグ | v4.9-rc2（v4.9-rc1 は含まない） | 【観測】GitHub の比較の API |
| 安定版 4.8.3 の修正のコミット | — | 【未確認】安定版の枝は調べていない |

**問題はいつ入ったか**: コミットの説明によると、「11 年前に一度直そうとした（4ceb5db9757a）が、s390 の問題で元に戻した（f33ea7f404e5）古い不具合」です【公式（コミットの説明）】。

## 3. 対象のリポジトリ

- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git
- 読んだもの: 修正のコミット 19be0eaf、修正の前の v4.8 の `mm/gup.c`、2022 年の 5535be30、今の v7.3 の `mm/gup.c`

## 4. 原因のファイル・関数

`mm/gup.c`（v4.8）:

| 関数 | 行 | 役割 |
|---|---|---|
| `__get_user_pages` | 569 行 `retry:` 〜 | 利用者のアドレスのページを、カーネルが使うために探す。無ければ `faultin_page` で用意して、探し直す（584 行 `goto retry`） |
| `follow_page_pte` | 63 | ページ表の行を見て、ページを返す。98 行: 書き込みを求めていて、行が書き込み不可なら、見つからないことにする |
| `faultin_page` | 354 | ページフォルトを起こして、ページを用意する。414〜415 行: COW が済んだら、`FOLL_WRITE` の印を外す |

## 5. 本来の正しい動作

- 読み取り専用・private にマップしたファイル（例: `mmap(…, PROT_READ, MAP_PRIVATE, fd, 0)`）に、`/proc/self/mem` などから強制的に書く（`FOLL_FORCE`）と、**その書き込みは、プロセスだけの写し（COW）に入る**。元のファイル（ページキャッシュ）は変わらない。
- 書き込み権限の無いファイルは、どんな経路でも変えられない。

## 6. 修正の前のコードの解説

`/proc/self/mem` への書き込みは、カーネルの中で `__get_user_pages(…, FOLL_WRITE | FOLL_FORCE)` でページを得て、そこに書きます。

```
__get_user_pages（v4.8、簡略化）:
  retry:
    page = follow_page_mask(アドレス, 印)          // 98 行: FOLL_WRITE があり、行が書き込み不可なら NULL
    if page が無い:
        faultin_page(アドレス, &印)                 // 書き込みのページフォルトを起こす
            → handle_mm_fault → do_wp_page          // COW: 写しを作る。VMA が書き込み不可なので、
                                                    //       写しも「書き込み不可・dirty」で入る
            → VM_FAULT_WRITE が返る
            → VMA が書き込み不可なら、印から FOLL_WRITE を外す   // 414〜415 行
              （「もう COW は済んだので、次は読むつもりで探してよい」）
        goto retry                                  // 584 行
    return page
```

`FOLL_WRITE` を外すのは、写しの行が書き込み不可のままなので、書き込みのつもりで探すと、永遠に見つからないからです（405〜413 行のコメント）。

## 7. 根本の原因

**崩れた前提**: 「`faultin_page` で COW を済ませたので、次に探して見つかるページは、その写しだ」。

**問題の経路**（状態の順。攻撃の手順ではありません）:

```
  時刻 →
  スレッド 1（/proc/self/mem に書く）            スレッド 2（同じプロセス）          そのアドレスの行の中身
  ─────────────────────────────────────────    ────────────────────────────────    ──────────────────────────
  ① follow_page: 書き込み不可 → NULL                                              ファイルのページ（読み取り専用）
  ② faultin_page → do_wp_page で写しを作る                                         写し（書き込み不可・dirty）
     FOLL_WRITE を外す
                                               ③ madvise(MADV_DONTNEED)           空（写しは捨てられた）
                                                  → 行を消す
  ④ retry: follow_page（もう FOLL_WRITE なし）
     → 読むためのページフォルト                                                    ファイルのページ（読み取り専用）
     → ファイルのページが返る
  ⑤ そのページに書く → ページキャッシュの中の、元のファイルの中身が変わる
```

- ② で外した印（「COW は済んだ」）は、③ の後では正しくありません。それなのに、④ は印を信じて、読むつもりで探しました。
- 確かめ（COW が済んだ）と使用（そのページに書く）の間に、別のスレッドが状態を変えた、TOCTOU です。
- コミットの説明: 「VM が並行に動くようになり、昔は理論上だった競合が、起こしやすくなった」。

## 8. 状態の図

```
                      ① の前       ② の後            ③ の後      ④ の後（修正の前）     ④ の後（修正の後）
  行の中身             ファイル      写し               空          ファイル               ファイル
  行の書き込み          不可          不可（dirty）      —           不可（dirty でない）    不可（dirty でない）
  印                   WRITE|FORCE  FORCE（WRITE 外す）             FORCE                  WRITE|FORCE|COW
  follow_page の結果                                              ファイルのページを返す  NULL（dirty でない）
                                                                  → 書いてしまう           → もう一度 COW する
```

## 9. 修正のコミットと差分

19be0eaf「mm: remove gup_flags FOLL_WRITE games from __get_user_pages()」（`include/linux/mm.h`、`mm/gup.c`、13 行の追加・2 行の削除）:

```c
+#define FOLL_COW	0x4000	/* internal GUP flag */

+static inline bool can_follow_write_pte(pte_t pte, unsigned int flags)
+{
+	return pte_write(pte) ||
+		((flags & FOLL_FORCE) && (flags & FOLL_COW) && pte_dirty(pte));
+}

-	if ((flags & FOLL_WRITE) && !pte_write(pte)) {
+	if ((flags & FOLL_WRITE) && !can_follow_write_pte(pte, flags)) {

 	if ((ret & VM_FAULT_WRITE) && !(vma->vm_flags & VM_WRITE))
-		*flags &= ~FOLL_WRITE;
+	        *flags |= FOLL_COW;
```

## 10. 修正の後のコードの解説

- `FOLL_WRITE` は外しません。代わりに、「COW を一度した」印 `FOLL_COW` を足します。
- 探し直すとき、書き込み不可の行でも、**「`FOLL_FORCE` と `FOLL_COW` があり、行が dirty（＝COW の写しが入っている）」なら書いてよい**とします。

## 11. 修正で問題が消える理由

7 節の ④ で、行に入っているのはファイルのページ（dirty でない）です。`can_follow_write_pte` は偽を返し、`follow_page` は NULL を返します。そのため、もう一度 `faultin_page` で COW が起き、写しに書くことになります。**使う直前に、行の状態で確かめ直す**形です。

## 12. 回帰テスト

修正のコミットには、テストがありません【観測】。

## 13. 同じ種類を防ぐ設計・実装の方法（と、その後の歴史）

**2016 年の修正の弱点**: 「dirty なら COW の写し」という判定は、「書き込み不可の行に dirty を付ける経路は、COW だけ」という前提に頼っています。

2022 年の 5535be30「mm/gup: fix FOLL_FORCE COW security issue and remove FOLL_COW」（David Hildenbrand、本流は v6.0-rc3 から【観測】）の説明によると:

- userfaultfd の `UFFDIO_CONTINUE` で、shmem のページを「読み取り専用・dirty」で入れられるようになった（9ae0f87d009c から）。
- そのため、tmpfs・shmem に限った Dirty COW（CVE-2022-2590）が起きた。
- 直し方: dirty の印に頼らず、**`PageAnonExclusive`（そのプロセスだけの匿名のページか）**で判定する。COW が本当に済んでいれば、行には自分だけの匿名のページが入っているはず。

【観測】今の v7.3 の `mm/gup.c` では、`FOLL_COW` はなく、`can_follow_write_common`（585〜609 行）が、`FOLL_FORCE`・private で書き込み可能になりうる VMA・`PageAnon(page) && PageAnonExclusive(page)` を確かめます。`can_follow_write_pte`（785 行）は、それに soft-dirty と userfaultfd の書き込み保護の確かめを足します。

**教訓**:

- 「済んだ」印は、**その物自体の性質**（このページは自分だけのもの）で確かめる。別の経路でも付けられる印（dirty）に頼らない。
- 同じ判定を、カーネルのほかの場所（`do_wp_page`、`mprotect` の `can_change_pte_writable`）と共通にする（2022 年のコミットの説明）。

## 14. 既存の低レイヤーの学習との関係

| 学んだこと | 課題 | この件での役割 |
|---|---|---|
| COW、`do_wp_page`、`PageAnonExclusive` | r01 の `fork_cow.md` | 中心。今のカーネルは、COW の使い回しの判定と、FOLL_FORCE の判定に同じ印を使う |
| ページ表の行の印（書き込み可・dirty） | p18・p20（xv6 のページ表と COW） | 判定の材料 |
| スレッドの競合 | p10・p25 | 錠の外で、別のスレッドが行を消した |

## 確かめていないこと

- 安定版 4.8.3 の修正のコミット。
- CVE の記録の割り当て元が「Chrome」になっている経緯。
- 2016 年の修正の後、2022 年までの間に、ほかの関連する修正があったか。
