# c2mermaid

C のソースコメントに書いた Mermaid 図を抜き出して、1 つの Markdown（またはソースファイルごとの Markdown）にまとめる。Python 3.10 以上、標準ライブラリだけ。

## 使い方

```sh
python3 c2mermaid.py <入力dir> [-o 出力パス] [--per-file] [--ext .c,.h,.S] [--check] [--watch]
```

| オプション | 内容 |
|---|---|
| `-o` | 出力先。既定は `docs/diagrams.md`（`--per-file` なら `docs/diagrams/`） |
| `--per-file` | ソースファイルごとに `<相対パス>.md` を作る |
| `--ext` | 対象の拡張子（カンマ区切り）。既定は `.c,.h` |
| `--check` | `mmdc`（mermaid-cli）があれば各図の構文を確かめ、誤りを `ファイル:行` 付きで表示する（なければ警告だけ） |
| `--watch` | ファイルが変わるたびに作り直す（ポーリング。`--interval` 秒ごと、既定 1 秒） |

## コメントの書き方

```c
/**
 * @brief ページフォルト処理        ← 見出しの下に説明として入る
 * ```mermaid
 * flowchart TD
 *   A[例外発生] --> B{ページ存在?}
 * ```
 */
void page_fault_handler(uint64_t addr);   ← 見出し（直後の関数・構造体・マクロの名前）

/**
 * @mermaid                        ← Doxygen 形式（\mermaid も可）
 * sequenceDiagram
 *   CPU->>IDT: 割り込み
 * @endmermaid
 */

// ```mermaid                       ← 行頭から続く // の行もまとめて 1 つのコメント
// graph LR
//   P --> Q
// ```

// mermaid                          ← VS Code 拡張 Mermaid Islands の書き方（エディタ上で描画される）
// graph LR
//   A --> B
// end-mermaid
int max(int x, int y);
```

### Mermaid Islands と併用する

[Mermaid Islands](https://github.com/primenumber/vscode-mermaid-islands)（0.2.0 で確認）は、`// mermaid` 〜 `// end-mermaid` の行コメントを VS Code の中で図として表示する。エディタで図を見ながら書き、このツールで Markdown にもまとめる、という使い分けができる。拡張のパーサ（`src/mermaidParser.ts`）について確かめたこと:

- C の言語 ID `c` のコメント記号は `//` だけ。`/* */` の中のマーカーは認識されない
- マーカーは大文字・小文字を区別する（`Mermaid` は不可）。`mermaid` の後ろはその行の終わりまで空白だけ
- 中身の各行は前後の空白を取り除き、空行を捨てる（字下げは表示に影響しない）
- `end-mermaid` を書き忘れると、次の `end-mermaid` までを 1 つの図として取る

`tests/test_c2mermaid.py` に拡張の正規表現を写し、両方が同じ図を取り出すことを確かめている（拡張そのものは動かしていない）。

- 行頭の ` * `・`//`（`///`・`//!` も）は 1 組だけ取り除き、図の中の相対的な字下げは残す
- 文字列・文字リテラルの中の `/*`・`//` はコメントとして扱わない
- コードの後ろに続く行コメント（`int a; // ...`）は対象外
- 見出しが見つからなければ `ファイル名:行番号`
- 閉じていないブロックは `ファイル:行` 付きで警告して読み飛ばす
- 出力はパスと行番号の順（毎回同じ）。目次と、元のソースへの相対リンク（`file.c#L42`）付き

## 処理の流れ

1. **lex**: 1 文字ずつ読む状態機械（コード・ブロックコメント・行コメント・文字列・文字リテラル）でコメントを取り出し、コメントと文字列を空白にした「コードだけの本文」を作る
2. **clean**: コメント記号を 1 組だけ取り除く
3. **find**: フェンスと `@mermaid` のブロック、`@brief` を探す。図の中身は共通の字下げだけを取り除く（`textwrap.dedent`）
4. **title**: コメントが閉じた後の「コードだけの本文」から、`#define` の名前、関数名（`名前(`）、`struct`・`union`・`enum` のタグ、`typedef ... } 名前;` を探す
5. **render**: 目次・見出し・リンク・mermaid のブロックを書く。見出しのアンカーは GitHub と同じ規則で作る

## テスト

```sh
python3 -m pytest -q tests        # pytest がなければ: python3 -m unittest discover -s tests
```

`tests/samples/` のサンプル（3 つの書式、字下げ、行コメント、文字列リテラル、閉じ忘れ、見出しなし、対象外の拡張子）と、出力の形式・順序・`--per-file`・`--ext`・`--check`（mmdc なし）・`--watch`。サンプルを変換した結果は `docs/diagrams.md`。

## 制限

- 見出しの検出は正規表現の簡易なもの。マクロで作った関数名（`DEFINE_FOO(name)`）や、関数ポインタの typedef は正しく取れないことがある
- `\mermaid` のオプション（`\mermaid{...}` など）は無視する。Doxygen の `\mermaid` コマンドの仕様（対応する版・オプション）は確かめていない
- 行の継続（行末の `\`）で続く `//` コメントは扱わない
