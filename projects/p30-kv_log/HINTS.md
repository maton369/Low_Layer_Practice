# p30-kv_log のヒント

## 段階 1（方向）

<details><summary>どこから作るか</summary>

レコードの encode・decode と CRC（ファイルなし）を作り、単体テストを通す。次に、1 つのファイルだけの Store（put・get・開き直し）、削除の印、切れた末尾の切り捨て、セグメントの切り替え、圧縮の順に足す。

</details>

## 段階 2（考え方）

<details><summary>切れた末尾</summary>

開くときに、最後のファイルを先頭から decode していき、読めなくなった番地で切る（set_len）。切らずに書き足すと、次に開いたときに、ごみの所で止まる。

</details>

<details><summary>圧縮の順番</summary>

どこで止まっても、開き直したときに正しくなる順番を考える。新しいファイルは、rename で一度に見えるようにする。古いファイルを消す順番は、削除の印がどこにあるかを考える。

</details>

## 段階 3（具体的な手順）

<details><summary>耐久性</summary>

File::sync_data（fdatasync）は、データとファイルの長さをディスクまで書かせる。ファイルの作成・rename・削除の後は、ディレクトリを File::open して sync_all する。

</details>
