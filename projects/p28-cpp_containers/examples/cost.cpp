// 読む順番: 前 docs/cpp_basics.md の 4 節 → このファイル → 次 run_observe.sh
// 使う: include/unique.hpp、std::unique_ptr
// 生のポインタと、Unique・std::unique_ptr で、同じことをする関数を並べる。run_observe.sh が -O2 の機械語を比べる。
#include <memory>

#include "unique.hpp"

// 1. 中身を読む: 3 つとも同じ機械語になるはず
int read_raw(int* p) { return *p; }
int read_unique(Unique<int>& p) { return *p; }
int read_std(std::unique_ptr<int>& p) { return *p; }

// 2. 持ち主を値で受け取って、そのまま捨てる（関数の終わりで delete する）。
// noipa: 関数をまたぐ最適化を全部止める（展開も、「この関数は何もしない」と見て呼び出しを消すこともさせない）。
// noinline だけでは、展開は止まったが、何もしない sink_unique の呼び出しが消され、ABI の違いが機械語から消えた【観測】
__attribute__((noipa)) void sink_raw(int* p) { delete p; }
__attribute__((noipa)) void sink_unique(Unique<int> p) { (void)p; }
__attribute__((noipa)) void sink_std(std::unique_ptr<int> p) { (void)p; }

// 3. 呼び出す側: 生のポインタを、持ち主の型に包んで渡す。delete はどこで起きるか
void call_raw(int* raw) { sink_raw(raw); }
void call_unique(int* raw) { sink_unique(Unique<int>(raw)); }
void call_std(int* raw) { sink_std(std::unique_ptr<int>(raw)); }
