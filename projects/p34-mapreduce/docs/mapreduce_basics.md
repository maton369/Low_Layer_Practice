# MapReduce の入門（p34-mapreduce、MIT 6.5840 Lab 1）

MIT 6.5840（Spring 2026）の Lab 1 で、MapReduce のコーディネーターとワーカーを Go で作りました。解答は、講義の規則でコードを公開できないので、`labs/6.5840` だけに置いています（`docs/SOURCES.md`）。

講義の AI ツールの方針（general.html の Collaboration policy）には、禁止の文はありません。ただし、提出したコードを全部説明できることを求めています。この資料は、そのための説明です。

この資料では、解答のコードを写さずに、次の 2 つを書きます。

- **何を決める必要があったか**
- **それが MapReduce の論文（Dean & Ghemawat、OSDI 2004）の何に対応するか**

結果（2026-12-19、コンテナの中、`go test -race`）:

- 課題のテスト 7 つ（`TestWc`・`TestIndexer`・`TestMapParallel`・`TestReduceParallel`・`TestJobCount`・`TestEarlyExit`・`TestCrashWorker`）が、1 回目に全部通りました。合計 121 秒です。
- 続けて 2 回動かしても全部通りました。わざと誤りを入れた 3 つの版のうち 2 つは失敗し、1 つ（rename を使わない）は通ってしまいました（5 節）。

## 読む順番

```
  0 docs/mapreduce_basics.md（この資料）
  1 前提: p27 の docs/workers_basics.md（Go の goroutine・context）、p25（仕事の配り方）
  2 課題文: https://pdos.csail.mit.edu/6.824/labs/lab-mr.html
  3 論文: MapReduce（OSDI 2004）の 3.3 節（Fault Tolerance）・3.6 節（Backup Tasks）
  4 解答（手元にあれば）: labs/6.5840/src/mr の rpc.go → coordinator.go → worker.go
```

## 1. 形

```
  入力のファイル 8 つ（pg-*.txt）           nReduce = 10
  ┌ map 0 ┐ ┌ map 1 ┐ … ┌ map 7 ┐         各 map は、出力の組を ihash(key) % 10 番目の箱に分け、
  │       │ │       │   │       │         箱 Y を mr-X-Y に書く（8 × 10 = 80 ファイル）
  └───┬───┘ └───┬───┘   └───┬───┘
      └─────┬───┴───────────┘             reduce Y は、mr-0-Y … mr-7-Y を全部読み、key で並べて
  ┌ reduce 0 ┐ … ┌ reduce 9 ┐             同じ key をまとめ、mr-out-Y に書く
```

- **コーディネーター**: 仕事の状態（まだ配っていない・配った時刻・済み）だけを持ちます。データは読みません。
- **ワーカー**: 「仕事をもらう → する → 済みを知らせる」を繰り返します。

reduce は、map が全部済むまで始められません。reduce Y は、全部の map が書いた mr-*-Y を読むからです。その間、仕事を聞きに来たワーカーには「待て」を返し、ワーカーは少し待ってから、また聞きます。

## 2. 落ちたのか、遅いだけなのか（SUBJECT の問い 1）

コーディネーターには、次の 3 つを区別する手段がありません。

- ワーカーが落ちた。
- 生きているが止まっている。
- 動いているが遅い。

どれも「済みの知らせが来ない」としか見えないからです。課題文の Hints にも、そのまま書かれています。

> The coordinator can't reliably distinguish between crashed workers, workers that are alive but have stalled for some reason, and workers that are executing but too slowly to be useful.

そこで、決めた時間（この lab では 10 秒）を過ぎた仕事を、「落ちた」とみなして別のワーカーに配り直します。

- 本当は遅いだけだった場合は、同じ仕事が 2 つのワーカーで同時に動き、両方が「済み」を知らせてきます。
- これを壊れずに受け止めるのが、次の 3 節です。

論文の 3.3 節（Worker Failure）では、マスターが定期的にワーカーへ ping を送り、返事がなければ落ちたとみなします。この lab は、ワーカーごとではなく、仕事ごとの経過時間で見ています。

論文は、落ちたワーカーが**済ませた map も**やり直す、とも書いています。

> Completed map tasks are re-executed on a failure because their output is stored on the local disk(s) of the failed machine and is therefore inaccessible. Completed reduce tasks do not need to be re-executed since their output is stored in a global file system.

この lab では、全部のワーカーが 1 つのファイルシステム（同じディレクトリ）を共有します。そのため、済んだ map の出力は、ワーカーが落ちても読めます。済んだ仕事をやり直す必要はありません。

## 3. 同じ仕事が 2 回動いても壊れない出力（SUBJECT の問い 2）

出力は、いつも「一時ファイルに全部書いて、閉じてから rename で正式な名前にする」ようにしています（`os.CreateTemp` と `os.Rename`）。

- **rename は原子的**: 同じファイルシステムの中なら、名前の置き換えは一度に起きます【仕様（POSIX rename(2)）】。読む人には、置き換える前の完全なファイルか、後の完全なファイルのどちらかしか見えません。
- **途中で落ちたら**: 書きかけの一時ファイルが残るだけです。名前が違うので、誰も読みません。
- **2 回済んだら**: 2 回 rename が起き、後のものが残ります。map と reduce の関数が決定的（同じ入力から同じ出力）なら、中身は同じです。

論文の 3.3 節（Semantics in the Presence of Failures）にも、同じ仕組みが書かれています。

> When a reduce task completes, the reduce worker atomically renames its temporary output file to the final output file. If the same reduce task is executed on multiple machines, multiple rename calls will be executed for the same final output file. We rely on the atomic rename operation provided by the underlying file system to guarantee that the final file system state contains just the data produced by one execution of the reduce task.

論文は、決定的でない関数の場合についても書いています。

- reduce R1 の出力と reduce R2 の出力が、同じ map M の**別々の実行**の出力を読んでいることがありえます。
- そのため、出力全体としては、どの 1 回の順番どおりの実行とも一致しないことがあります。それぞれの reduce の出力は、何かしらの順番どおりの実行と一致します。

これは「やり直しても同じ結果になる（冪等）」の前提が、決定的な関数にあることを示しています。

**コーディネーターの側**: 配り直した仕事に、元のワーカーから遅れて「済み」が届いても、そのまま「済み」にします。論文のマスターも、もう済んだ map の完了の知らせは無視します。どちらでも結果は同じです。

## 4. 終わり方

`main/mrcoordinator.go` は、`Done()` が true を返すと終わります。ワーカーの終わり方は、次の 2 つの道を用意しました。

- 全部済んだ後に仕事を聞いたワーカーには、「終われ」を返します。
- コーディネーターがもう終わっていて RPC が届かなければ、ワーカーも終わります。課題文の決まりで、「届かなければ、仕事は済んだとみなしてよい」とされています。

`TestEarlyExit` は、ワーカーとコーディネーターが、全部の出力を書き終える前に終わらないことを確かめます。

## 5. 確かめ

【観測】続けて 2 回動かしても、7 つのテストは 2 回とも全部通りました（123 秒・117 秒）。

わざと誤りを入れた版を、解答の写しで動かしました（`labs/6.5840/run_mr_checks.sh`。公開しない）。

| 誤り | 結果 |
|---|---|
| 10 秒たっても、別のワーカーに配り直さない | 400 秒の打ち切りまで終わらない（落ちたワーカーの仕事が、永久に running のまま）。【推測】止まったのは `TestCrashWorker` |
| reduce の終わりを待たずに、全体を終える | `TestWc` が出力の誤りで失敗 |
| 一時ファイルと rename を使わず、出力を直接書く | **テストが通ってしまった** |

**直接書いても、テストが通った理由**【推測】:

- `TestCrashWorker` のワーカーは、map・reduce の関数の途中で落ちます。出力を書き始める前に落ちるなら、書きかけのファイルは生まれません。
- 書いている途中で落ちても、配り直した仕事が `os.Create` でファイルを空にしてから、全部を書き直します。そのため、最後には完全なファイルが残ります。
- 直接書くのが壊れるのは、次のような場合です。
  - 遅いだけのワーカーと、配り直したワーカーが、同じファイルを同時に書く。
  - reduce が、書きかけの mr-X-Y を読んでしまう。
- これらは、関数が 10 秒以上止まり、しかもちょうど出力を書いている間に重なったときにしか起きません。テストは、その重なりをほとんど作りません。
- **rename の効き目は、このテストでは確かめられていません。** 論文と POSIX の約束（3 節）に頼っています。

## 6. 論文の Backup Tasks（3.6 節）

遅いワーカー（straggler）が最後の数個の仕事を抱えていると、全体の終わりが遅れます。論文の 3.6 節によると、原因はいろいろあります。

- 壊れかけのディスクで、読みが 30 MB/s から 1 MB/s に落ちた。
- ほかの仕事と CPU を取り合った。
- 初期化の不具合でプロセッサのキャッシュが切れ、100 倍遅くなった。

対策として、終わりが近づいたら、動いている仕事の予備（backup）を別のワーカーでも実行し、先に済んだ方を採ります。

> As an example, the sort program described in Section 5.3 takes 44% longer to complete when the backup task mechanism is disabled.

この lab では、予備の実行は作っていません。課題文は、作るなら「落ちずに動いているときに、余計な仕事を配らないこと」を確かめると書いています。10 秒で配り直す仕組みは、遅いワーカーにも、遅れて効く予備の実行になっています。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| コーディネーター | coordinator（論文では master） | 仕事を配り、状態を持つプロセス |
| straggler | straggler | 最後の数個の仕事を、異常に遅く抱えているワーカー |
| 原子的な rename | atomic rename | 名前の置き換えが一度に起き、途中の状態が見えないこと |
| 冪等 | idempotent | 何回実行しても、1 回実行したのと同じ結果になること |
| 部分障害 | partial failure | 全体のうち一部だけが落ちる・遅くなること。分散システムの基本の難しさ |
