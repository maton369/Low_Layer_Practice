# C++ の所有権とコンテナの入門（p28-cpp_containers、cpp_bridge）

p01・p06 の C では、「この malloc の結果は、誰がいつ free するか」を、コメントと注意で守っていました。C++ では、それを **型** で表し、コンパイラに守らせます。この課題では、`std::vector` と `std::unique_ptr` の小さな版（`Vec`・`Unique`）を作り、同じテストを本物にも流して、動きが同じことを確かめました。CS144（p29）と BusTub（p30〜）の前提です。

結果（2026-12-18）:

- `make test`: 31/31（ASan・UBSan 付き）。そのうち 10 項目は、`std::vector` と自作の `Vec` の両方に流しています。
- `make validate`: OK。
- `tests/mutants.sh`: わざと誤りを入れた 6 つの版は、どれも失敗しました（テストの項目・ASan・LeakSanitizer・コンパイルのどれかで）。

## 読む順番

```
  0 docs/cpp_basics.md（この資料）
  1 前提: p01 の docs/memory_basics.md（箱と番地）、p06（malloc と free）
  2 include/vec.hpp（先頭の図: 確保と生成を分ける）→ include/unique.hpp
  3 tests/test_containers.cpp → tests/mutants.sh → examples/cost.cpp → examples/run_observe.sh
```

## 1. RAII: 解放を、オブジェクトの寿命の終わりに結びつける

C++ では、オブジェクトがスコープを抜けるとき（`}` に来たとき、`return` したとき、例外で抜けたとき）、必ずデストラクタが呼ばれます。そこで「資源の解放」をデストラクタに書いておけば、どの道で抜けても漏れません。これを RAII（Resource Acquisition Is Initialization）と言います。

```cpp
{
  Unique<Tracker> a = make_unique_ptr<Tracker>(1);
  throw std::runtime_error("leave");   // 例外で抜けても、a のデストラクタが delete する
}
```

【観測】テスト 14 で、例外で抜けた後に生きている `Tracker` は 0 でした。C で同じことをするには、すべての `return` の前に `free` を書く必要があります。

## 2. コピーとムーブ: どの箱の持ち主が変わるか

```
  Vec<int> a = [10, 20]          a.data_ ──> ヒープの塊 A [10][20]

  コピー Vec<int> b = a;         b.data_ ──> 新しい塊 B [10][20]   （要素を 1 つずつ写す。a と b は別物）

  ムーブ Vec<int> c = std::move(a);
                                 c.data_ ──> 塊 A [10][20]         （塊の持ち主が a から c に移る。要素は写さない）
                                 a.data_ = nullptr、size 0          （a は空。a のデストラクタは何も解放しない）
```

- コピーは「中身の複製」、ムーブは「持ち主の交代」です。ムーブは、ポインタと数を 3 つ写すだけなので、要素の数によらず一定の時間で済みます。
- `Unique` はコピーを禁止します（`= delete`）。コピーを許すと、2 つの `Unique` が同じものを持ち、両方が delete して二重解放になります。【観測】`tests/mutants.sh` でコピーを許すと、型の性質のテスト（`is_copy_constructible`）が失敗しました。

### Rule of 0 / 3 / 5

デストラクタ・コピーコンストラクタ・コピー代入・ムーブコンストラクタ・ムーブ代入の 5 つは、組で考えます。

- 資源を直接持つ型（`Vec`・`Unique`）は、5 つを自分で決める（Rule of 5）。1 つでも書くと、コンパイラが作るほかのものが正しくなくなることがあるからです。
- 資源を持つ型をメンバーに持つだけの型は、1 つも書かない（Rule of 0）。メンバーの 5 つが、正しく組み合わされます。

## 3. vector が伸びるとき: 確保と生成を分け、例外に備える

`Vec` は、容量が足りなくなったら 2 倍の塊を確保し、要素を移します。【観測】`std::vector`（libstdc++ 15）も `Vec` も、容量は 1 → 2 → 4 → … → 128 と伸びました。

### 確保と生成を分ける

`::operator new(n * sizeof(T))` は、生のメモリを確保するだけで、`T` を作りません。`T` を作るのは placement new（`::new (場所) T(…)`）、壊すのは明示的なデストラクタの呼び出し（`p->~T()`）です。容量 8 の塊に要素が 5 つなら、作られている `T` は 5 つだけです。

### 移すのはムーブかコピーか: move_if_noexcept

伸びるとき、要素を新しい塊に移します。

| 要素の型 | 移し方 | 理由 |
|---|---|---|
| ムーブが `noexcept`（例外を投げないと約束） | ムーブ | 速い。途中で失敗しない |
| ムーブが `noexcept` でない、コピーできる | コピー | ムーブの途中で例外が出ると、もう移した要素を元に戻せない（戻すのにもムーブが要り、それも投げうる）。コピーなら元が残っている |

【観測】テスト 3・4 で、`noexcept` のムーブの型は「ムーブ 7 回・コピー 0 回」、`noexcept` でない型は「コピー 7 回・ムーブ 0 回」で移されました（`std::vector` も `Vec` も同じ）。**ムーブのコンストラクタに `noexcept` を付け忘れると、vector の伸長がすべてコピーになり、遅くなります**。

### 強い例外保証

途中のコピーで例外が出たら、新しい塊に作った分を壊して返し、元の塊はそのまま残します。呼び出し元から見ると、`push_back` は「全部成功」か「何も変わらない」かのどちらかです。【観測】テスト 5 で、3 つ目のコピーで例外を投げさせると、`Vec` の数・容量・値は元のままで、`Tracker` の漏れもありませんでした。

### 自分の要素を渡されたとき（v.push_back(v[0])）

`v[0]` は、古い塊の中の要素への参照です。古い要素を移して古い塊を返してから新しい要素を作ると、消えた箱から読むことになります。**新しい要素を、古い要素を移す前に作ります**。【観測】`tests/mutants.sh` で順番を逆にすると、ASan が「heap-use-after-free」（解放後の使用）で止めました。

## 4. 観測: Unique は本当に「費用ゼロ」か

`examples/cost.cpp` を `-O2` でコンパイルし、機械語を比べました（`examples/run_observe.sh`）【観測】。

### 大きさ

`sizeof(Unique<int>)` も `sizeof(std::unique_ptr<int>)` も、ポインタ 1 つと同じでした（テスト 13）。

### 参照で渡すと、たどる回数が 1 つ増える

```
read_raw(int* p)                    read_unique(Unique<int>& p)     read_std(std::unique_ptr<int>& p)
  ldr w0, [x0]                        ldr x0, [x0]                     ldr x0, [x0]
  ret                                 ldr w0, [x0]                     ldr w0, [x0]
                                      ret                              ret
```

スマートポインタへの参照は、「ポインタを持つ箱」を指すので、たどる回数が 1 つ増えます。所有権を移さない関数には、スマートポインタではなく、中身への参照かポインタ（`int&`・`int*`）を渡します（C++ Core Guidelines の F.7 と同じ考え方）【推測（Core Guidelines は、この環境では読んでいない）】。

### 値で渡すと、ABI が変わる

持ち主を値で受け取って捨てる関数と、その呼び出し側の機械語です。`sink_*` には `noipa`（関数をまたぐ最適化を止める）を付けています。

```
call_raw(int* raw):                call_unique(int* raw):   （call_std も同じ）
  b sink_raw                         str x0, [sp]          ← ポインタをスタックに置く
                                     mov x0, sp            ← その番地を渡す
sink_raw(int*):                      bl  sink_unique
  cbz x0, …                          ldr x0, [sp]          ← 戻った後、呼び出し側が
  b operator delete                  bl  operator delete       delete する
                                     …（例外のときの後始末: _Unwind_Resume の道）
                                   sink_unique(Unique<int>):
                                     ret                   ← 受け取った側は何もしない
```

- 生のポインタは、レジスタ（x0）に入れて渡し、受け取った側が delete します。
- `Unique`・`std::unique_ptr` は、デストラクタのある型なので、レジスタではなく **メモリの番地** で渡され、**呼び出し側が壊します**（Itanium C++ ABI の決まり。aarch64 の Linux もこれを使う【推測（ABI の文書は読んでいない。機械語から読み取った）】）。呼び出し側には、例外が飛んできたときの後始末の道も入ります。
- そのため、「`unique_ptr` を値で渡すのは、生のポインタと全く同じ費用」ではありません。ほとんどの場合は気にしなくてよい差ですが、とても多く呼ばれる関数では効きます。

### 最適化が観測を消す

【観測】最初は `sink_*` に何も付けずにコンパイルし、3 つの `call_*` は同じ機械語になりました（`sink` が呼び出し側に展開された）。`noinline` を付けると、展開は止まりましたが、コンパイラが「`sink_unique` は何もしない」と見て、呼び出しそのものを消しました。`noipa` で初めて、ABI の違いが見えました。**機械語で比べるときは、比べたいものが最適化で消えていないかを確かめます**。

## 5. 実物を読む: libstdc++ の vector の伸長

libstdc++ 15 の `bits/vector.tcc`（コンテナの `/usr/include/c++/15/bits/vector.tcc`）の `_M_realloc_append`。`push_back` で容量が足りないときに呼ばれます。

```cpp
      pointer __new_start(this->_M_allocate(__len));
      ...
	_Guard_alloc __guard(__new_start, __len, *this);

	// The order of the three operations is dictated by the C++11
	// case, where the moves could alter a new element belonging
	// to the existing vector.  This is an issue only for callers
	// taking the element by lvalue ref (see last bullet of C++11
	// [res.on.arguments]).

	// If this throws, the existing elements are unchanged.
	_Alloc_traits::construct(this->_M_impl,
				 std::__to_address(__new_start + __elems),
				 std::forward<_Args>(__args)...);

	if _GLIBCXX17_CONSTEXPR (_S_use_relocate())
	  {
	    // Relocation cannot throw.
	    __new_finish = _S_relocate(__old_start, __old_finish,
				       __new_start, _M_get_Tp_allocator());
	    ...
	  }
	else
	  {
	    ...
	    // Guard the new element so it will be destroyed if anything throws.
	    _Guard_elts __guard_elts(__new_start + __elems, _M_impl);

	    __new_finish = std::__uninitialized_move_if_noexcept_a(
			     __old_start, __old_finish,
			     __new_start, _M_get_Tp_allocator());
```

| | この課題の Vec | libstdc++ |
|---|---|---|
| 新しい要素を作る順番 | 古い要素を移す前（自分の要素を渡されても安全） | 同じ（コメントで理由を説明している） |
| 移し方 | `std::move_if_noexcept` | `__uninitialized_move_if_noexcept_a`（同じ考え方） |
| 失敗の後始末 | `try` / `catch` で壊して返す | 後始末をするデストラクタを持つ小さな型（`_Guard_alloc`・`_Guard_elts`）を置く。RAII で書いている |
| 例外を投げない移動 | ない | `_S_use_relocate()` が真なら、`_S_relocate` で移す（例外が出ないので、後始末が要らない）【推測（`_S_use_relocate` の条件は読んでいない）】 |

libstdc++ は、後始末そのものも RAII（`_Guard_*`）で書いています。`try` / `catch` で書くと、後始末の場所が増えるたびに書き忘れが起きやすくなります（この課題の `Vec` を書いている途中でも、新しい要素を壊し忘れる誤りをしました）。

## 用語

| 用語 | 英語 | 意味 |
|---|---|---|
| RAII | Resource Acquisition Is Initialization | 資源の解放を、オブジェクトのデストラクタに結びつける書き方 |
| ムーブ | move | 中身を写さず、持ち主を移すこと。移された側は「空」になる |
| noexcept | noexcept | この関数は例外を投げない、という約束 |
| 強い例外保証 | strong exception guarantee | 失敗したら、呼ぶ前の状態のまま残る、という約束 |
| placement new | placement new | 確保済みのメモリの上に、オブジェクトを作る書き方 |
| Rule of 0/3/5 | rule of zero/three/five | デストラクタ・コピー・ムーブの関数を、組で決める決まり |
| ABI | application binary interface | 機械語の上での呼び出しの決まり（引数をどこに置くか、誰が壊すか） |
