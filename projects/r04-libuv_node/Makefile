# r04 の確かめ。コンテナの中で動かす（AGENTS.md §7）。
#   make check    観測のプログラムの構文の確かめ
#   make observe  観測（examples/run_observe.sh）
NODE ?= /work/labs/node22/node

.PHONY: check observe
check:
	$(NODE) --check examples/observe.js
	bash -n examples/run_observe.sh

observe:
	bash examples/run_observe.sh
