# r01 の確かめ。コンテナの中で動かす（AGENTS.md §7）。
#   make check    観測のプログラムを、AGENTS.md §4 の旗（Sanitizer 付き）でビルドして動かす
#   make observe  ftrace の観測（特権のコンテナ lab-priv の root で動かす）
include ../common.mk

DEMOS := cow_demo epoll_demo incore
BUILD := build

.PHONY: check observe clean
check: $(addprefix $(BUILD)/,$(DEMOS))
	$(BUILD)/epoll_demo
	$(BUILD)/incore examples/run_observe.sh
	# PFN は root でないと 0 に見える。ここでは、Sanitizer が誤りを報告しないことだけを確かめる
	$(BUILD)/cow_demo

$(BUILD)/%: examples/%.c | $(BUILD)
	$(CC) $(CFLAGS) $(SAN) -o $@ $<

$(BUILD):
	mkdir -p $@

observe:
	bash examples/run_observe.sh

clean:
	rm -rf $(BUILD)
