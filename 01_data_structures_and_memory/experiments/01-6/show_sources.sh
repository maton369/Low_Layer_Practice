#!/usr/bin/env bash
# 01-6 Read の対象を表示する（Go の Minimal Version Selection、import の循環の検出）。
#   docker compose run --rm lab bash 01_data_structures_and_memory/experiments/01-6/show_sources.sh
set -euo pipefail
g="$(go env GOROOT)/src/cmd/go/internal"
ls "$g/mvs"
sed -n '/^\/\/ Package mvs/,/^package/p' "$g/mvs/mvs.go"
grep -n "^func buildList\|^func BuildList\|par.Work\|queue\|visited\|seen" "$g/mvs/mvs.go" | head -20
awk '/^func buildList\(/,/^}/' "$g/mvs/mvs.go" | head -80
echo "== import cycle"
grep -rn "import cycle not allowed" "$g/load/"*.go | head -5
grep -n "func (p \*Package) setLoadPackageDataError\|stk.Push\|ImportStack\|func reusePackage" "$g/load/pkg.go" | head -12
