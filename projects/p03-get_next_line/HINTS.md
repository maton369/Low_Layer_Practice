# p03-get_next_line のヒント

## 段階 1（方向）

<details><summary>状態</summary>

1 回の read で読んだ中に改行があっても、その後ろの部分は次の呼び出しで使う。呼び出しをまたいで残る「持ち越し」の文字列が必要。

</details>

## 段階 2（考え方）

<details><summary>手順の形</summary>

1. 持ち越しに改行が含まれるまで、read して持ち越しの後ろに足す（read が 0 なら EOF）
2. 持ち越しの先頭から改行まで（または全部）を行として切り出す
3. 残りを新しい持ち越しにする

</details>

<details><summary>エラー</summary>

read が -1 を返したら、持ち越しを解放して NULL を返す。解放しないと次の呼び出しで古い内容が出る。

</details>

## 段階 3（具体的な手順）

<details><summary>複数の fd（発展）</summary>

fd をキーにした小さな連結リスト（p01-libft の t_list）に、fd ごとの持ち越しを置く。EOF に達した fd の要素は取り除いて解放する。

</details>
