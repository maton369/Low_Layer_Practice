# p27-go_workers のヒント

## 段階 1（方向）

<details><summary>枠</summary>

容量 limit のバッファ付きチャネルに 1 つ入れたら枠を取った、取り出したら返した。満杯なら、入れる側が待つ。

</details>

## 段階 2（考え方）

<details><summary>待つところは全部 select</summary>

チャネルの送信・受信で待つところは、`select` で `ctx.Done()` と並べる。並べていない待ちは、止める知らせが届かない。

</details>

<details><summary>最初のエラー</summary>

`sync.Once` で最初のエラーだけを覚え、子の ctx を cancel する。

</details>

## 段階 3（具体的な手順）

<details><summary>終わり方</summary>

`sync.WaitGroup` で始めた goroutine を数え、返す前（Stream なら out を閉じる前）に `Wait` する。

</details>
