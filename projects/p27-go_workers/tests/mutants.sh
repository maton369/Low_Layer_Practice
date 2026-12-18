#!/usr/bin/env bash
# テスト自体の確認（ミューテーション）: 解答にわざと誤りを入れた版を作り、テストがそれぞれを失敗にするかを見る。
# 使い方: tests/mutants.sh（p27-go_workers の中で）
set -u
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mutant() {
  local name=$1 from=$2 to=$3
  rm -rf "$work/m"; mkdir -p "$work/m"; cp go.mod workers.go workers_test.go "$work/m/"
  python3 - "$work/m/workers.go" "$from" "$to" <<'PY'
import sys
path, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path).read()
assert text.count(old) == 1, old
open(path, "w").write(text.replace(old, new))
PY
  if (cd "$work/m" && go test -race -count=1 -timeout 60s . > "$work/log" 2>&1); then
    echo "  NG   $name: テストが通ってしまった"
  else
    echo "  OK   $name: $(grep -E -- '--- FAIL|WARNING: DATA RACE|panic: test timed out' "$work/log" | sort -u | head -3 | sed 's/^ *//' | cut -c1-60 | tr '\n' '/')"
  fi
}
mutant "Map が、始めた goroutine の終わりを待たない" "	wg.Wait()
	if firstErr != nil {" "	if firstErr != nil {"
mutant "Stream が、ctx を見ずに結果を送る" "				select {
				case out <- Result[R]{Index: index, Value: v, Err: err}:
				case <-ctx.Done():
				}" "				out <- Result[R]{Index: index, Value: v, Err: err}"
mutant "最初のエラーで残りを止めない" "			firstErr = err
			cancel()" "			firstErr = err"
mutant "枠の数を limit の 2 倍にする" "	slots := make(chan struct{}, limit)
	var wg sync.WaitGroup
	var once sync.Once" "	slots := make(chan struct{}, limit*2)
	var wg sync.WaitGroup
	var once sync.Once"
