# p10-philosophers のヒント

## 段階 1（方向）

<details><summary>どの値を誰が守るか</summary>

先に、共有する値（フォーク・最後に食べた時刻・食べた回数・止まったか・標準出力）と、それを守る mutex の表を書く（`src/philo.h` の先頭）。表にない値を 2 つのスレッドで触っていたら、そこが誤り。

</details>

## 段階 2（考え方）

<details><summary>デッドロックを防ぐ</summary>

待ちグラフに輪ができないようにする。全員が同じ順番（番号の小さいフォークが先）で取れば、輪はできない。時間をずらすだけでは、起きにくくなるだけ。

</details>

<details><summary>死を書いた後に誰も書かない</summary>

「止まったか」の印を、出力の mutex で守る。書く前に、同じ mutex の中で印を見る。死を書くのと、印を立てるのも、同じ mutex の中で行う。

</details>

## 段階 3（具体的な手順）

<details><summary>眠り方</summary>

1 回で長く眠らず、500 µs ずつ刻んで「終わりの時刻」と比べる。眠っている間に止まったら、すぐ戻る。

</details>

<details><summary>ログを正しさの証拠にする</summary>

フォークを置く前に「is sleeping」を書く。置いてから書くと、ログの上で隣と食べる時間が重なって見える。

</details>
