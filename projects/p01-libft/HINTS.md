# p01-libft のヒント

段階 1 から順に、必要な分だけ読む。

## 段階 1（方向）

<details><summary>memmove</summary>

コピー元とコピー先のどちらが前にあるかで、コピーの向きを変える。

</details>

<details><summary>strlcpy・strlcat</summary>

size は「終端の NUL を含めた dst の大きさ」。size が 0 のとき dst には何も書かない。

</details>

<details><summary>split</summary>

先に「何個の部分があるか」を数えてから配列を確保する。

</details>

## 段階 2（考え方）

<details><summary>memmove</summary>

dst が src より後ろにあり、2 つが重なっているときに前から写すと、まだ読んでいない src を先に上書きしてしまう。その場合だけ末尾から写す。

</details>

<details><summary>itoa</summary>

負の数は、符号を外す前に long などの広い型へ移すか、負のまま 1 桁ずつ取り出す（`-(n % 10)`）。

</details>

<details><summary>lstmap</summary>

f の結果からノードを作るのに失敗したら、f が返した content も del で解放する必要がある（ノードに入る前なので、lstclear では解放されない）。

</details>

## 段階 3（具体的な手順）

<details><summary>strlcat</summary>

1. dst の中で、size の範囲内に NUL があるかを探し、dst の長さ dlen を求める（なければ dlen = size）
2. dlen == size なら、何も書かずに size + strlen(src) を返す
3. それ以外は、size − dlen − 1 文字までを写して NUL を付け、dlen + strlen(src) を返す

</details>
