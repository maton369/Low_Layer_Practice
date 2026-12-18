#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# この環境で結果が変わらないため外した誤り（docs/container_basics.md 6 節）: マウントの変化をホストに伝えないように
# しない（MS_PRIVATE を外す）。このコンテナのマウントは、もともと全部 private（shared: の印が 0 個）。
# 使い方: tests/mutants.sh（lab-priv の root で、make test の後に、p11-container の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mutant() {
  local name=$1 file=$2 from=$3 to=$4
  rm -rf "$work/src"; mkdir -p "$work/src"; cp go.mod *.go "$work/src/"; rm -f "$work/src"/*_test.go
  python3 - "$work/src/$file" "$from" "$to" <<'PY'
import sys
path, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path).read()
assert text.count(old) == 1, old
open(path, "w").write(text.replace(old, new))
PY
  (cd "$work/src" && go build -o "$work/ctr" . 2> "$work/build.log") || { echo "  ?? $name: ビルドできない"; head -3 "$work/build.log"; return; }
  if timeout 300 tests/run_tests.sh "$work/ctr" build/probe > "$work/log" 2>&1; then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -c FAIL "$work/log") 項目で失敗 → $(grep FAIL "$work/log" | head -2 | sed 's/^ *FAIL //' | tr '\n' '/')"
  fi
}
mutant "PID namespace を作らない" run.go "syscall.CLONE_NEWPID | " ""
mutant "UTS namespace を作らない" run.go " | syscall.CLONE_NEWUTS" ""
mutant "/proc をマウントし直さない" init.go '	if err := syscall.Mount("proc", "/proc", "proc", syscall.MS_NOSUID|syscall.MS_NOEXEC|syscall.MS_NODEV, ""); err != nil {' '	if err := error(nil); err != nil {'
mutant "古い / を外さない" init.go '	if err := syscall.Unmount("/.oldroot", syscall.MNT_DETACH); err != nil {
		return fmt.Errorf("unmount old root: %w", err)
	}
	return os.Remove("/.oldroot")' '	return nil'
mutant "cgroup に入れない" run.go "		UseCgroupFD: true," "		UseCgroupFD: false,"
