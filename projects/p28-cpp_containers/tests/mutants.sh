#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p28-cpp_containers の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags="-std=c++20 -Wall -Wextra -Wpedantic -Werror -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -Wno-unused-variable -Wno-unused-parameter"
mutant() {
  local name=$1 file=$2 from=$3 to=$4
  rm -rf "$work/include"; cp -r include "$work/include"
  python3 - "$work/include/$file" "$from" "$to" <<'PY'
import sys
path, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path).read()
assert text.count(old) == 1, old
open(path, "w").write(text.replace(old, new))
PY
  if ! c++ $flags -I"$work/include" -o "$work/t" tests/test_containers.cpp 2> "$work/build.log"; then
    echo "  OK   $name: コンパイルで止まる（$(grep -m1 -oE 'error: .{0,60}' "$work/build.log")）"
    return
  fi
  if ASAN_OPTIONS=detect_leaks=1 timeout 60 "$work/t" > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c 'FAIL' "$work/log") 項目で失敗 $(grep -m1 -oE 'ERROR: (AddressSanitizer|LeakSanitizer): [a-z-]+' "$work/log") → $(grep 'FAIL' "$work/log" | head -2 | sed 's/^ *FAIL //' | cut -c1-45 | tr '\n' '/')"
  fi
}
mutant "移すのをいつもムーブにする（move_if_noexcept を使わない）" vec.hpp "T(std::move_if_noexcept(data_[built]))" "T(std::move(data_[built]))"
mutant "古い要素を移してから、新しい要素を作る" vec.hpp "    T* slot;
    try {
      slot = ::new (static_cast<void*>(fresh + size_)) T(std::forward<Args>(args)...);
    } catch (...) {
      ::operator delete(fresh);
      throw;
    }
    try {
      relocate_into(fresh);
    } catch (...) {
      // 移す途中で失敗: 2 で作った新しい要素も壊し、塊を返す。古い要素は手つかずなので、Vec は元のまま
      slot->~T();
      ::operator delete(fresh);
      throw;
    }
    adopt(fresh, new_cap);" "    relocate_into(fresh);
    adopt(fresh, new_cap);
    T* slot = ::new (static_cast<void*>(fresh + size_)) T(std::forward<Args>(args)...);"
mutant "移す途中の例外で、作った分を壊さない" vec.hpp "      while (built > 0) fresh[--built].~T();
      throw;" "      throw;"
mutant "Vec のムーブに noexcept を付けない" vec.hpp "  Vec(Vec&& other) noexcept" "  Vec(Vec&& other)"
mutant "デストラクタで要素を壊さない" vec.hpp "    clear();
    ::operator delete(data_);" "    ::operator delete(data_);"
mutant "Unique のコピーを許す（ポインタを写すだけ）" unique.hpp "  Unique(const Unique&) = delete;" "  Unique(const Unique&) = default;"
