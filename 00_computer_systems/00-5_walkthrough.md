# 00-5 解説: ELF リーダー、Go の cgo 呼び出し、ABI の破壊の調査、Rust の C-unwind

演習はエージェントが実演した（`AGENTS.md` §2）。設計は `DESIGN.md` の 00-5、出力は `RESULTS.md` の 00-5。

---

## 1. Build: `exercises/00-5-elfread/elfread.go`

### ファイルの先頭 64 バイト（Elf64_Ehdr）

| 位置 | 大きさ | 欄 | 読み方 |
|---|---|---|---|
| 0 | 4 | マジック `7f 45 4c 46`（`\x7fELF`） | 違えば `ErrNotELF` |
| 4 | 1 | EI_CLASS（2 = 64 ビット） | 違えば `ErrUnsupported` |
| 5 | 1 | EI_DATA（1 = リトルエンディアン） | 違えば `ErrUnsupported` |
| 16 / 18 | 2 / 2 | e_type / e_machine | testdata/hello は 2（ET_EXEC）/ 183（EM_AARCH64） |
| 24 | 8 | e_entry | 実行を始めるアドレス |
| 40 | 8 | e_shoff | セクションヘッダ表の位置 |
| 58 / 60 / 62 | 2 / 2 / 2 | e_shentsize / e_shnum / e_shstrndx | 1 項目の大きさ（64）、個数、名前の文字列表の番号 |

00-1 の `Uint32BE` と同じく、決まった位置から決まった幅を `binary.LittleEndian` で読むだけ。

### 名前は 2 段階で引く

セクションヘッダには名前の文字列がなく、文字列表（`.shstrtab`）の中の位置（sh_name）だけがある。

```
Sections[e_shstrndx] = .shstrtab の位置と大きさ → その範囲を読む → sh_name の位置から NUL まで = 名前
```

シンボルも同じで、`.symtab` の sh_link が名前の表（`.strtab`）の番号を指す。

### 入力を信頼しない

ELF はプログラムを解析するツール（デバッガ、ウイルス検査、コンテナイメージの検査）が外部から受け取るファイル。値の検査を省くと、壊れたファイルで範囲外を読んで panic するか、巨大な size で大量のメモリを確保する。

| 検査 | 例 |
|---|---|
| オフセット + 大きさの折り返し | `off+n < off`（00-1 の符号なしの折り返し） |
| 大きさの上限 | 1 GiB を超える読み込みを拒否 |
| 番号の範囲 | `e_shstrndx >= e_shnum`、`sh_link >= セクション数` |
| 文字列 | 位置が表の外、NUL で終わらない |

### 途中で分かったこと（テストが失敗した理由）

1. 最初は、テスト自身の実行ファイルを読む設計にした。`go test` が実行するテストバイナリには `.symtab` がなく、シンボルのテストが失敗した。`go test -c` と `go build` の出力にはあった。テストの中で `testdata/hello` を `go build` して使う形に変えた。
2. `debug/elf` と大きさが合わないセクションがあった。すべて `.debug_*` で、Go のリンカが圧縮していた（`SHF_COMPRESSED`）。`debug/elf` の `Size` は展開後の大きさで、ファイル上の大きさは `FileSize`。参照実装の API の意味を確かめずに比べると、正しい実装を誤りと判定する。
3. 不正値のテストで `e_shstrndx = 0xFFFF` を使ったが、これは SHN_XINDEX（「本当の番号はセクション 0 の sh_link にある」）という予約値だった。仕様の予約値を確かめ、0x7FFF に変えた。

### レビュー（Step 6）

| 区分 | 指摘 |
|---|---|
| 改善すべき | `Symbols()` は呼ぶたびに `.strtab` と `.symtab` を読み直す。何度も呼ぶ用途ならキャッシュする |
| 任意 | プログラムヘッダ（セグメント）を読んでいない。`readelf -l` 相当を足すと、§3 のセグメントの話と対応が取れる |
| 問題なし | すべての位置・大きさ・番号の検査、エラーの種類の区別（`errors.Is` で判定できる）、`io.ReaderAt` で必要な範囲だけ読む |

---

## 2. Read: Go の cgo 呼び出し（`src/runtime/cgocall.go`、Go 1.27.5）

ファイル先頭のコメントが、Go から C を呼ぶ手順を説明している。

1. cgo が生成したコードが `runtime.cgocall(_cgo_Cfunc_f, frame)` を呼ぶ。
2. `cgocall` は `entersyscall` を呼ぶ。「so as not to block other goroutines or the garbage collector」。C の関数がいつ戻るか分からないので、システムコールと同じく、この M（OS スレッド）が P（Go のコードを実行する権利）を手放せる状態にする。
3. `asmcgocall` が **g0 のスタック**（OS が確保した大きなスタック）に切り替えてから C の関数を呼ぶ。goroutine のスタックは小さく、伸ばすときに移動する（00-3 のスタック伸長の検査）ので、それを知らない C のコードを上では動かせない。
4. 戻ったら goroutine のスタックに戻り、`exitsyscall` で P を取り直す。P が他の M に渡っていたら待つ。

00-3 との対応:
- Go の ABI（レジスタ R0〜R15、callee-saved なし）と C の ABI（AAPCS64、x19〜x28 は callee-saved）は違う。生成コード（`_cgo_Cfunc_f`）が引数を frame 構造体から C の規約に並べ直す。C から Go に戻る方向（コールバック）では `crosscall2` が「restores the callee-save registers for gcc」。
- 1 回の cgo 呼び出しで、スタックの切り替え 2 回と、スケジューラの状態の変更 2 回が起きる。観測した 53〜60 ns（Go の呼び出しの 28〜41 倍）はこのコスト。

実務での意味: 小さな C の関数を何百万回も呼ぶと、計算より呼び出しのコストが大きくなる。cgo を使うなら、1 回の呼び出しでまとめて処理させる（配列を渡す）。

---

## 3. Investigate: ライブラリを更新したら、再ビルドしていないアプリが壊れた

`experiments/00-5/investigate/`。

### 症状

libshape 1.0 でビルドしたアプリは `w=3 h=4 area=12` を出す。ライブラリを 1.1 に置き換えただけで、`*** stack smashing detected ***` で異常終了した。

### 手順と観測

1. **読み込みは成功しているか**: `readelf -d` でアプリは `NEEDED libshape.so.1`、ライブラリの `SONAME` も `libshape.so.1`。`ldd` でも見つかっている。関数名（`shape_init`・`shape_area`）も 1.0 と同じ。→ リンクと読み込みの段階では何も起きていない。
2. **スタックプロテクタを外すと**: `w=1 h=3 area=12`。値がずれている。面積だけは正しい（ライブラリの中で、ライブラリの配置で計算しているため）。
3. **構造体の配置を比べる**: `gdb` の `ptype /o struct shape` で、アプリのデバッグ情報では 8 バイト（w@0 h@4）、ライブラリ 1.1 では 12 バイト（kind@0 w@4 h@8）。
4. **何が起きたか**: アプリは自分のスタックに 8 バイトの `struct shape` を確保し、そのアドレスを `shape_init` に渡す。1.1 の `shape_init` は 12 バイトの構造体だと思って書く。

```
アプリの s（8 バイト）:   [ w | h ] [ スタックの続き（canary など） ]
1.1 が書く:               [kind=1| w=3 | h=4 ]
アプリが読む s.w, s.h:    [  1   |  3  ]
```

   12 バイト目までの書き込みが s の外（canary）を壊し、`main` の戻る前の検査で止まった。
5. **ASan でも見つからない**: アプリを ASan 付きでビルドし直しても、`w=1 h=3` と出て正常終了した。ASan は、自分がコンパイルしたコードの読み書きだけを検査する。不正な書き込みはライブラリ（ASan なし）の中で起きている。

### 根本原因

ライブラリ 1.1 は、公開ヘッダの構造体にフィールドを足して **ABI を壊した** のに、soname（libshape.so.1）を変えなかった。関数名と引数が同じなので、リンカと ld.so は互換と見なした。

### 修正

| 修正 | 結果 |
|---|---|
| A: soname を libshape.so.2 に上げる | 古いアプリは .so.1 を探し続けるので正常。.so.1 がなければ起動時に `cannot open shared object file`（黙って壊れるより調べやすい） |
| B: 不透明型（構造体の中身を公開せず、確保もアクセスもライブラリの関数で行う） | フィールドを足しても、再ビルドしていないアプリが正しく動いた |

### 再発防止

- 公開する構造体は最初から不透明型にする（`FILE *` や OpenSSL の多くの型が同じ設計）。公開するなら、予約フィールドや大きさのフィールド（Windows API の `cbSize`）で拡張に備える。
- ABI を壊したら soname を上げる。CI で ABI の差分を検査する（libabigail の `abidiff` など。この環境には入っておらず試していない）。
- 運用: ライブラリだけを更新するとき（OS のパッケージ更新、コンテナのベースイメージの更新）、そのライブラリに依存するバイナリを再ビルドすべきかを確認する。

---

## 4. Step 8: 実務の変更を読む（Rust の `C-unwind` ABI、RFC 2945）

- RFC 2945（開始 2019-04-03、rust-lang/rfcs#2945、追跡 Issue rust-lang/rust#74990）
- 問題: `rustc` は「`extern "C"` の関数はアンワインド（panic や C++ の例外によるスタックの巻き戻し）しない」と仮定し、LLVM はそれを前提に最適化していた。そのため、panic が `extern "C"` の境界を越えると **未定義動作** だった。
- 解決: 新しい ABI 文字列 `"C-unwind"` を追加した。アンワインドが境界を越えることを許す。従来の `"C"` では、`panic=unwind` のとき、panic が外に出ようとしたら **abort** する。

| panic の方式 | ABI | Rust の panic が境界に来たとき | 他の言語のアンワインドが来たとき |
|---|---|---|---|
| unwind | `"C-unwind"` | 越えて巻き戻す | 越えて巻き戻す |
| unwind | `"C"` | abort | 未定義動作 |
| abort | `"C-unwind"` | abort | abort |
| abort | `"C"` | abort | 未定義動作 |

- 段階的な導入:
  - Rust 1.71.0（2023-07）: `C-unwind` を安定化。「For this initial stabilization, _no change_ is made to the existing ABIs (e.g. "C"), and unwinding across them remains undefined behavior.」
  - Rust 1.81.0（2024-09）: 「As of 1.81, the non-unwind ABIs (e.g., "C") will now abort on uncaught unwinds, closing the longstanding soundness problem.」

**00-3 との対応**: 00-3 の Rust の実験で、`extern "C" fn use_divmod` の機械語に `panic_cannot_unwind` の呼び出しと例外表（`GCC_except_table`）があった。`divmod` の panic（0 除算）が `use_divmod` から外に出ようとしたら abort するための仕組みで、Rust 1.81 で入ったこの挙動そのもの。

ここから言えること:
- ABI には、引数の渡し方だけでなく「例外がその境界を越えてよいか」も含まれる。
- 未定義動作を定義済みの挙動（abort）に変えるのに、新しい ABI の追加（1.71）と既定の挙動の変更（1.81）の 2 段階、1 年以上をかけた。既存のコードを壊さないための進め方。

確認した資料: https://rust-lang.github.io/rfcs/2945-c-unwind-abi.html、https://blog.rust-lang.org/2023/07/13/Rust-1.71.0/、https://blog.rust-lang.org/2024/09/05/Rust-1.81.0/（2026-12-17）。
