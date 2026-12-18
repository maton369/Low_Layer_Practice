# p25-thread_pool のヒント

## 段階 1（方向）

<details><summary>持つもの</summary>

列（輪の形の配列: 先頭の位置と数）、状態（動いている・残りを片付けて止める・すぐ止める）、mutex 1 つ、条件変数 2 つ（「空でない」と「満杯でない」）。

</details>

## 段階 2（考え方）

<details><summary>待つ</summary>

`pthread_cond_wait` は、mutex を放して眠り、起きたら取り直して戻る。起きても条件が成り立っているとは限らないので、`while` で囲んで見直す。

</details>

<details><summary>止める</summary>

状態を変えてから、2 つの条件変数を両方とも `broadcast` する。ワーカーは「止められた・列が空」なら終わる。投入する人は、起きたら状態を見直して −1 で戻る。

</details>

## 段階 3（具体的な手順）

<details><summary>仕事の実行</summary>

列から取り出したら、mutex を放してから仕事を実行する。持ったまま実行すると、ほかの全員が止まる。

</details>
