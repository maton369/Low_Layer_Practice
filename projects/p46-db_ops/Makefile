# p46-db_ops。PostgreSQL 17（postgres:17-alpine）のコンテナの中で、demos/run.sh を動かす。
# AGENTS.md §7: lab 以外のコンテナを一時的に使うときは --memory 1g --cpus 2、1 つずつ。
# --init: PID 1 に小さな init を置く（sh が PID 1 だと、pg_ctl が起動した postgres がその子になり、引数なしの wait が終わらない）
# パイプの途中の失敗も、make の失敗にする（grep が成功しても、実演の確かめの失敗を見落とさない）
SHELL := /bin/bash
.SHELLFLAGS := -o pipefail -c
IMAGE := postgres:17-alpine
RUN   := docker run --rm --init --memory 1g --cpus 2 -v "$(CURDIR)":/p46:ro $(IMAGE) sh /p46/demos/run.sh

.PHONY: demo test
demo:
	$(RUN)

# 実演の確かめ（CHECK）が全部通れば 0
test:
	$(RUN) | grep -E "CHECK|all checks|SOME CHECKS"
