#!/usr/bin/env bash
# 学習環境の動作確認。コンテナ内で実行する。
#   docker compose run --rm lab scripts/verify-env.sh                     # 通常の権限で確認
#   docker compose --profile priv run --rm lab-priv scripts/verify-env.sh # namespace / perf も確認
# 各チェックは独立しており、失敗しても続行して最後に失敗数を返す（どの機能が使えないかを一覧するため）。
set -u

fail=0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

check() { # check <説明> <コマンド...>
  local desc=$1; shift
  if out=$("$@" 2>&1); then
    printf 'OK   %-38s %s\n' "$desc" "$(head -1 <<<"$out")"
  else
    printf 'FAIL %-38s %s\n' "$desc" "$(tail -1 <<<"$out")"
    fail=$((fail + 1))
  fi
}

# 「失敗すること」を確かめる。Sanitizer が不正なメモリアクセスを検出して異常終了するかを見る。
expect_fail() { # expect_fail <説明> <期待する出力の正規表現> <コマンド...>
  local desc=$1 pattern=$2; shift 2
  out=$("$@" 2>&1)
  if [ $? -ne 0 ] && grep -qE "$pattern" <<<"$out"; then
    printf 'OK   %-38s %s\n' "$desc" "$(grep -m1 -oE "$pattern" <<<"$out")"
  else
    printf 'FAIL %-38s 期待した検出がない: %s\n' "$desc" "$(tail -1 <<<"$out")"
    fail=$((fail + 1))
  fi
}

echo "== ツールチェーン"
check "gcc"                 gcc --version
check "g++"                 g++ --version
check "clang"               clang --version
check "cmake"               cmake --version
check "go"                  go version
check "rustc"               rustc --version
check "cargo clippy"        cargo clippy --version
check "qemu-system-riscv64" qemu-system-riscv64 --version
check "riscv64 gcc"         riscv64-linux-gnu-gcc --version
check "gdb-multiarch"       gdb-multiarch --version
check "man 2 (syscalls)"    man -w 2 read

echo "== Sanitizer"
cat >"$work/oob.c" <<'EOF'
#include <stdlib.h>
int main(void) { int *p = malloc(4 * sizeof *p); int v = p[4]; free(p); return v; }
EOF
cat >"$work/ub.cpp" <<'EOF'
#include <climits>
int main(int argc, char **) { int x = INT_MAX; return x + argc; }
EOF
expect_fail "C ASan (heap-buffer-overflow)" "heap-buffer-overflow" \
  bash -c "gcc -g -fsanitize=address,undefined -o $work/oob $work/oob.c && $work/oob"
expect_fail "C++ UBSan (signed overflow)" "signed integer overflow" \
  bash -c "clang++ -std=c++20 -g -fsanitize=undefined -fno-sanitize-recover=all -o $work/ub $work/ub.cpp && $work/ub"

echo "== Go / Rust"
# C のソースと同じディレクトリに置くと、Go は cgo なしの C ファイルとしてビルドを拒否するため分ける。
mkdir "$work/race"
cat >"$work/race/race_test.go" <<'EOF'
package race
import ("sync"; "testing")
func TestRace(t *testing.T) {
	n := 0; var wg sync.WaitGroup
	for i := 0; i < 2; i++ { wg.Add(1); go func() { defer wg.Done(); n++ }() }
	wg.Wait()
}
EOF
printf 'module race\ngo 1.27\n' >"$work/race/go.mod"
expect_fail "go test -race (data race)" "DATA RACE" bash -c "cd $work/race && go test -race ./..."
check "cargo new + test" bash -c "cd $work && cargo new -q --vcs none rs && cd rs && cargo test -q"

echo "== OS の観測"
check "strace"              strace -f -e trace=openat true
check "gdb (batch)"         gdb -batch -ex 'info functions main' "$work/oob"
check "/proc"               cat /proc/self/status

echo "== 特権が必要なもの（lab では FAIL でよい。lab-priv で確認する）"
check "unshare (user+pid ns)" unshare --user --map-root-user --pid --fork true
check "cgroup v2 mount"     bash -c "grep -q cgroup2 /proc/mounts && cat /sys/fs/cgroup/cgroup.controllers"
check "perf stat (software)" perf stat -e task-clock true
check "perf stat (hardware)" perf stat -e cycles,cache-misses true

echo
echo "失敗: $fail 件"
exit "$fail"
