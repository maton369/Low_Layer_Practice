# p31-btree のヒント

## 段階 1（方向）

<details><summary>どこから作るか</summary>

ページの形（encode・decode）とキャッシュ（ディスクなしでも、写しの読み書きができる）を先に作る。木は、葉 1 枚の get・insert から始め、葉の分割 → 内部の節の分割 → root の分割、範囲検索、削除の順に足す。check（不変条件）を早く作り、毎回呼ぶ。

</details>

## 段階 2（考え方）

<details><summary>再帰で書く</summary>

insert_into(節, キー) は、その節が分かれたら (仕切り, 右の節) を返す。親は、それを自分に入れ、自分が分かれたら、さらに上へ返す。delete も同じく、「下限を割ったか」を返し、親が直す。

</details>

<details><summary>どの子へ下りるか</summary>

keys[i] と同じキーは、children[i+1] の側にある（分割で、右の葉の一番小さいキーを仕切りにしたから）。key 以下のキーの数（upper bound）が、下りる子の番号。

</details>

## 段階 3（具体的な手順）

<details><summary>比べ合わせ</summary>

std の BTreeMap に同じ操作をして、毎回同じ結果か見る。max_keys を 4 にすると、少ない操作で分割・併合が起きる。キャッシュを 3〜4 枠にすると、追い出しと書き戻しも試される。

</details>
