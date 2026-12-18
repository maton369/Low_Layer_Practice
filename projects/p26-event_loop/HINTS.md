# p26-event_loop のヒント

## 段階 1（方向）

<details><summary>1 周の形</summary>

「一番早いタイマーまでの時間で epoll_wait → 返った fd のコールバック → 時刻の来たタイマー」を、見張るものがなくなるか止められるまで繰り返す。

</details>

## 段階 2（考え方）

<details><summary>fd の表</summary>

fd の番号をそのまま添字にした配列に、見張り（events・コールバック・引数）を入れる。epoll_event の data に fd を入れておけば、知らせから見張りを引ける。

</details>

<details><summary>見張りの決め方</summary>

読みは基本いつも、書きは送り残しがあるときだけ。溜まりすぎたら読みを止める（背圧）。

</details>

## 段階 3（具体的な手順）

<details><summary>止めた fd</summary>

events を 0 にした fd は、epoll から外す（EPOLL_CTL_DEL）。表に残すと、相手が閉じた（EPOLLHUP）で起こされ続ける。

</details>

<details><summary>古い知らせ</summary>

1 回の epoll_wait の知らせを処理する途中で、fd が閉じられて使い直されることがある。fd ごとに世代の番号を持ち、data に入れて確かめる。

</details>
