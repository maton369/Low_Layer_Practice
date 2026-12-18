# p28-cpp_containers のヒント

## 段階 1（方向）

<details><summary>確保と生成を分ける</summary>

`::operator new(n * sizeof(T))` で生のメモリを確保し、`::new (場所) T(…)` で 1 つずつ作り、`p->~T()` で壊し、`::operator delete(p)` で返す。

</details>

## 段階 2（考え方）

<details><summary>伸ばし方</summary>

新しい塊を確保 → 新しい要素を先に作る → 古い要素を `std::move_if_noexcept` で移す → 古い要素を壊して古い塊を返す。途中で例外が出たら、新しい塊に作った分を壊し、新しい塊を返して投げ直す。

</details>

<details><summary>代入</summary>

引数を値で受け取って入れ替える（copy-and-swap）と、コピー代入とムーブ代入を 1 つで書け、自分への代入と例外にも強い。

</details>

## 段階 3（具体的な手順）

<details><summary>Unique</summary>

コピーは `= delete`。ムーブは `std::exchange(other.ptr_, nullptr)` で持ち主を移す。ムーブ代入は `reset(other.release())`。

</details>
