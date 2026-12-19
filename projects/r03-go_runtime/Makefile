# r03 の確かめ。コンテナの中で動かす（AGENTS.md §7）。
#   make check    観測のプログラムの gofmt・go vet・ビルド
#   make observe  観測（examples/run_observe.sh）
.PHONY: check observe
check:
	$(MAKE) -C examples/observe check

observe:
	bash examples/run_observe.sh
