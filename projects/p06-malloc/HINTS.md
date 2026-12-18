# p06-malloc のヒント

## 段階 1（方向）

<details><summary>ブロックの形</summary>

返すポインタの直前に、ブロックの大きさと「使用中か」を書いたヘッダを置く。free ではポインタから一定のバイト数を引いてヘッダを読む。ヘッダを 16 バイトにすると、返すポインタの 16 バイト境界も保ちやすい。

</details>

<details><summary>デバッグ</summary>

自作の malloc の中では printf を使えない（再帰する）。p04-hexdump で作った表示や、write だけで書く小さな関数で、ゾーンの中身を表示する。gdb で `LD_PRELOAD` 付きのプログラムを動かすには `set environment LD_PRELOAD=...`。

</details>

## 段階 2（考え方）

<details><summary>ゾーン</summary>

ゾーン（mmap した領域）を連結リストでつなぎ、各ゾーンの中をブロックの列として扱う。空きブロックを探すときは、まずゾーンを、次にその中のブロックを順に見る（first fit）。見つからなければ新しいゾーンを mmap する。

</details>

<details><summary>calloc</summary>

再利用したブロックは前の内容が残っている。mmap した直後のページは 0 だが、再利用したブロックは自分で 0 にする。

</details>

## 段階 3（具体的な手順）

<details><summary>LD_PRELOAD で最初に呼ばれるとき</summary>

ライブラリの初期化の前に malloc が呼ばれることがある（動的リンカや libc の初期化）。初期化は「最初の malloc の呼び出しで行う」形にし、静的に初期化できる mutex（`PTHREAD_MUTEX_INITIALIZER`）を使う。

</details>
