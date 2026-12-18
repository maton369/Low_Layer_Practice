# p23-supervisor。make → supervisor、make test → テスト、make validate → テスト自体の確認。
include ../common.mk

SRC := $(wildcard src/*.c)
HELPERS := build/helpers/fail build/helpers/ignore_term build/helpers/fdhog

.PHONY: all test validate clean
all: supervisor

supervisor: $(SRC) src/supervisor.h
	$(CC) $(CFLAGS) -Isrc -o $@ $(SRC)

build/helpers/%: tests/helpers/%.c
	@mkdir -p build/helpers
	$(CC) $(CFLAGS) -o $@ $<

test: $(HELPERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) -Isrc -o build/supervisor $(SRC)
	tests/run_tests.sh build/supervisor build/helpers

validate: $(HELPERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o build/v_supervisor tests/reference/starter/main.c
	@if tests/run_tests.sh build/v_supervisor build/helpers > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build supervisor
