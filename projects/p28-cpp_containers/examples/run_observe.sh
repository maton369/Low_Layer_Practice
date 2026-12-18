#!/usr/bin/env bash
# docs/cpp_basics.md の観測。
# 実行: docker compose run --rm lab bash projects/p28-cpp_containers/examples/run_observe.sh
cd "$(dirname "$0")/.." || exit 1
out=$(mktemp -d)
c++ -std=c++20 -O2 -fno-asynchronous-unwind-tables -Iinclude -c examples/cost.cpp -o "$out/cost.o" || exit 1
show() {
  # 関数 1 つの機械語を、objdump で表示する（名前は C++ の名前の飾り付けを戻して探す）
  echo "--- $1"
  objdump -d -C --no-show-raw-insn "$out/cost.o" | awk -v name="$1" '
    /^[0-9a-f]+ </ { on = ($0 ~ "<" name "\\("); next } on && /^$/ { on = 0 } on { sub(/^ *[0-9a-f]+:\t/, "  "); print }'
}
echo "===== 1. 中身を読む関数の機械語（-O2）"
for f in read_raw read_unique read_std; do show "$f"; done
echo "===== 2. 持ち主を値で受け取って捨てる関数の機械語（-O2）"
for f in sink_raw sink_unique sink_std; do show "$f"; done
echo "===== 3. 呼び出す側の機械語（-O2）"
for f in call_raw call_unique call_std; do show "$f"; done
echo "===== 4. libstdc++ の vector の伸長（/usr/include/c++/15/bits/vector.tcc）"
sed -n '556,640p' /usr/include/c++/15/bits/vector.tcc | grep -n -E "_M_realloc_append|_M_check_len|_S_use_relocate|__relocate_a|__uninitialized_move_if_noexcept_a|_Guard"
rm -rf "$out"
