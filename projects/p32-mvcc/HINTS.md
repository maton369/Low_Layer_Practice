# p32-mvcc のヒント

## 段階 1（方向）

<details><summary>どこから作るか</summary>

1 つのスレッドで、版の表・begin・get・put・commit（確かめなし）を作り、スナップショットのテストを通す。次に WAL と開き直し、分離のレベル、並行（錠）、gc の順に足す。

</details>

## 段階 2（考え方）

<details><summary>何を確かめれば異常を防げるか</summary>

ロスト更新は「自分が書くキーを、begin の後に誰かが書いた」。書き込みスキューは「自分が読んだキーを、begin の後に誰かが書いた」。どちらも、キーの一番新しい版の時刻と start_ts を比べれば分かる。

</details>

<details><summary>錠を分ける</summary>

commit どうしは 1 人ずつにする（確かめから版を足すまでの間に、ほかの commit が割り込まないように）。読む人は、版の表を短く読むだけにする。fsync の間に持つ錠を、読む人が取らないようにする。

</details>

## 段階 3（具体的な手順）

<details><summary>gc</summary>

動いているトランザクションの start_ts を数えておく（同じ start_ts が複数ありうるので、数で持つ）。abort と drop でも外す。

</details>
