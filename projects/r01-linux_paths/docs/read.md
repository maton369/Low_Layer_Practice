# read(2) とページキャッシュ（r01）

`read(fd, buf, 4096)` が、ファイルの中身をどこから持ってくるかを辿ります。行番号は Linux v7.3 です。全体と入口は `linux_paths.md`。

## 1. 経路

コンテナの中のファイル（`/var/tmp/r01.dat`）を読む場合です。コンテナの根は overlayfs で、その下が ext4 です【観測】（`stat -f` が overlayfs を返した。ext4 の関数が記録された）。

| 段 | ファイル:行 | 関数 | 何をするか |
|---|---|---|---|
| 1 | `fs/read_write.c:723` | `SYSCALL_DEFINE3(read, ...)` | |
| 2 | `read_write.c:705` | `ksys_read()` | fd から `struct file` を得て、ファイルの位置を渡す |
| 3 | `read_write.c:554` | `vfs_read()` | 565 行 `rw_verify_area` で範囲を確かめ、574 行で `new_sync_read` へ |
| 4 | `read_write.c:483` | `new_sync_read()` | `kiocb`（要求）と `iov_iter`（利用者の buf）を作り、493 行 `f_op->read_iter` を呼ぶ |
| 5 | `fs/overlayfs/file.c:323` | `ovl_read_iter()` | 339 行 `backing_file_read_iter(realfile, …)`: 下の層の本当のファイルに渡す |
| 6 | `fs/ext4/file.c:132` | `ext4_file_read_iter()` | 149 行 `generic_file_read_iter` へ（暗号化・DAX などでなければ） |
| 7 | `mm/filemap.c:2975` | `generic_file_read_iter()` | 3016 行 `filemap_read` へ（O_DIRECT でなければ） |
| 8 | `filemap.c:2787` | `filemap_read()` | ページキャッシュから取り、利用者の buf に写す（下の 2 節） |
| 9 | `filemap.c:2686` | `filemap_get_pages()` | キャッシュを探す。無ければ先読みする |
| 10 | `filemap.c:2469` | `filemap_get_read_batch()` | xarray を探して、folio を集める |

**外れたとき**（キャッシュに無いとき）に足される経路:

| 段 | ファイル:行 | 関数 | 何をするか |
|---|---|---|---|
| 11 | `filemap.c:2714` → `mm/readahead.c:577` | `page_cache_sync_ra()` | 何ページ先まで読むかを決める |
| 12 | `readahead.c:222` | `page_cache_ra_unbounded()` | folio を作って xarray に入れ（錠をかけ、まだ中身は無い）、まとめて読みに出す |
| 13 | `readahead.c:160` | `read_pages()` | 174 行 `aops->readahead(rac)`: ファイルシステムに頼む |
| 14 | `fs/ext4/readpage.c:342` → 137 | `ext4_readahead()` → `ext4_mpage_readpages()` | ファイルの位置をディスクのブロックに変え、bio（ブロック層への要求）を作って出す（274〜317 行） |
| 15 | `filemap.c:2717` | `filemap_get_read_batch()`（2 回目） | 作った folio を拾う |
| 16 | `filemap.c:2563` | `filemap_update_page()` | 中身がまだなら、folio の錠が外れる（読み終わる）まで待つ。コメント:「先に出した先読みが終わるのを、たいていここで待つ」 |

## 2. 簡略化した流れ

`filemap_read()` と `filemap_get_pages()` を、ふつうの場合だけに絞った擬似コードです【簡略化】。

```
filemap_read(要求, 利用者の buf):                         // filemap.c:2787
    繰り返す（buf がいっぱいになるか、ファイルの終わりまで）:
        folio の一覧 = filemap_get_pages(要求)
        ファイルの終わりを越えていれば終わる               // 2836
        最初の folio に「使った」印（LRU のため）           // 2853 folio_mark_accessed
        各 folio について:
            利用者の buf に写す                             // 2875 copy_folio_to_iter（ここで copy_to_user）
            位置を進める

filemap_get_pages(要求):                                   // filemap.c:2686
    一覧 = xarray から、位置 index からの folio を集める   // 2704
    一覧が空なら:                                          // 外れ
        同期の先読み（index から何ページか）を出す         // 2714 page_cache_sync_ra
        一覧 = もう一度集める                              // 2717
    一覧の最後の folio に先読みの印があれば:
        非同期の先読みを出す（次の分を、今のうちに）       // 2728 filemap_readahead
    最後の folio の中身がまだなら:
        読み終わるのを待つ                                 // 2737 filemap_update_page
```

## 3. データ構造と図

**ページキャッシュ**: ファイル（inode）ごとに `address_space` があり、その `i_pages` が xarray（基数木の一種）です。添字は「ファイルの中のページの番号」、値は folio（1 枚以上の物理ページのまとまり）です。

```
  inode（/var/tmp/r01.dat、1 MiB）
    └ i_mapping → address_space
                    └ i_pages（xarray）       添字 = ファイルの位置 ÷ 4096
                        ┌────┬────┬────┬────┬────┬───── … ─────┐
                        │ 0  │ 1  │ 2  │ 3  │ 4  │       255     │
                        ├────┼────┼────┼────┼────┼───── … ─────┤
         外れの前        │ ・ │ ・ │ ・ │ ・ │ ・ │       ・      │  （【観測】incore: 0 / 256）
         1 回目の後      │ F  │ F  │ F  │ F  │ ・ │       ・      │  （【観測】incore: 4 / 256）
                        └────┴────┴────┴────┴────┴───── … ─────┘
                          F = folio（物理ページ）。4096 バイトを 1 回読んだのに、4 ページ入った = 先読み
```

**folio の状態の印**（ページの flags）:

| 印 | 意味 | この経路での使われ方 |
|---|---|---|
| locked | 誰かが中身を作っている | 先読みが作った直後は locked。読み終わると外れ、待つ人が起こされる |
| uptodate | 中身がディスクと同じ | `filemap_get_read_batch` は、uptodate でない folio で集めるのを止める（2494 行） |
| readahead | ここまで来たら、次の先読みを出す | 2727 行で調べる |

**計算量**: xarray の探索は、木の高さ（1 段で 64 に分かれる。ファイルの大きさを n ページとして log₆₄ n）です【簡略化】。xv6 の `bget` は、バッファの一覧を順に見ます（バッファの数に比例）。

## 4. CPU・並行性

- **錠なしで探す**: `filemap_get_read_batch` は、`rcu_read_lock()` の中で xarray を読みます（2478 行）。同時に別の CPU が folio を消すかもしれないので、`folio_try_get` で参照を取った後に、`xas_reload` で「まだ同じ場所にあるか」を確かめます（2486〜2489 行）。読むだけの多数の CPU が、錠を取り合いません。
- **I/O を待つ**: 中身がまだの folio は、`folio_put_wait_locked` で錠が外れるまで眠ります（2586 行）。ディスクの読み込みが終わると、完了の処理が folio の錠を外し、待つ人を起こします【推測（完了の処理は読んでいない）】。
- **利用者のメモリに写す**: `copy_folio_to_iter`（2875 行）で、カーネルの folio から利用者の buf へ写します。ここで利用者のページフォルトが起きることもあります。

## 5. 観測

`run_observe.sh` の 1 節（7.0.14-linuxkit）【観測】:

| 関数 | 外れ（キャッシュ 0/256） | 当たり（キャッシュ 4/256） |
|---|---|---|
| `ksys_read` | 18 | 18 |
| `filemap_read` | 17 | 17 |
| `filemap_get_pages` | 15 | 15 |
| `filemap_get_read_batch` | 17 | 15 |
| `page_cache_sync_ra` | 1 | — |
| `read_pages` | 1 | — |
| `ext4_readahead` | 1 | — |

- 回数が 1 より多いのは、`dd` の起動のときの read（動的リンカーが共有ライブラリの見出しを読む、など）も入っているためです。それらは、もうキャッシュにあります。
- 外れの回だけ、先読みの 3 つが 1 回ずつ現れました。`filemap_get_read_batch` が 2 回多いのは、2704 行（空だった）と 2717 行（先読みの後）の 2 回呼ばれる経路を通ったためです【推測: 1 回分はこれで説明できるが、もう 1 回の理由は未確認】。
- 【観測】コンテナの中では `/proc/sys` が読み取り専用で、`drop_caches` を書けませんでした。そこで、`dd iflag=nocache`（`posix_fadvise(POSIX_FADV_DONTNEED)`）でこのファイルのキャッシュだけを捨てました。作った直後のファイルは、`sync` で書いてからでないと捨てられませんでした（【推測】DONTNEED は、まだ書いていない dirty なページを捨てない）。

## 6. なぜこの形か・トレードオフ

- **ページキャッシュを 1 つにまとめる**: read も mmap も、同じ folio を使います。xv6 のような固定の数のバッファではなく、空いているメモリ全部をキャッシュにします。メモリが足りなくなると、LRU で古いものから捨てます（`folio_mark_accessed` がその材料）。
- **先読み**: ディスクは、小さな読み込みを何度も出すより、まとめて出す方が速い（特に回転するディスク）。順に読むプログラムが多いので、読んだ先を先に読んでおきます。外れた予想は、メモリと I/O の無駄になります。
- **層を重ねる（overlayfs）**: コンテナのイメージの層を、コピーせずに重ねられます。代わりに、read のたびに 1 段（`ovl_read_iter` → `backing_file_read_iter`）が増えます。

## 7. xv6 との対応

| xv6 | Linux v7.3 |
|---|---|
| `sysfile.c:69` `sys_read` → `file.c:108` `fileread` → `fs.c:510` `readi` | `read_write.c:723` → `vfs_read` → `f_op->read_iter` → … → `filemap_read` |
| `bio.c:92` `bread`: バッファを探し、無ければ 98 行 `virtio_disk_rw` で 1 ブロックを読み、終わるまで眠る | `filemap_get_pages`: 無ければ先読みで何ページもまとめて出し、必要な folio だけ待つ |
| `either_copyout`（`readi` の中）で利用者に写す | `copy_folio_to_iter` |

## 参考

- Linux v7.3: `fs/read_write.c`、`fs/overlayfs/file.c`、`fs/ext4/file.c`、`fs/ext4/readpage.c`、`mm/filemap.c`、`mm/readahead.c`
- man `read(2)`、`posix_fadvise(2)`、`mincore(2)`
