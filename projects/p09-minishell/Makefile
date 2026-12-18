# p09-minishell。make → minishell、make test → bash との比較と対話のテスト、make validate → テスト自体の確認。
include ../common.mk

SRC := $(wildcard src/*.c)

.PHONY: all test validate clean
all: minishell

minishell: $(SRC) src/minishell.h
	$(CC) $(CFLAGS) -Isrc -o $@ $(SRC)

build/minishell: $(SRC) src/minishell.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -Isrc -o $@ $(SRC)

# ASan のリーク検出は、シェル自身のリークを見る（exec した子と、_exit で終わる子は対象外）。
test: build/minishell
	tests/run_tests.sh build/minishell

validate:
	@mkdir -p build
	$(CC) $(CFLAGS) -o build/v_minishell tests/reference/starter/main.c
	@if tests/run_tests.sh build/v_minishell > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build minishell
