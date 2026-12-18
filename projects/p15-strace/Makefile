# p15-strace。make → ft_strace、make test → strace との比較、make validate → テスト自体の確認。
include ../common.mk

SRC := $(wildcard src/*.c)
PROGS := build/progs/basic build/progs/signals build/progs/forker

.PHONY: all test validate clean
all: ft_strace

# システムコールの番号 → 名前の表は、この環境のヘッダから作る（tools/gen_syscall_names.sh）。
build/syscall_names.h: tools/gen_syscall_names.sh
	@mkdir -p build
	tools/gen_syscall_names.sh > $@

ft_strace: $(SRC) src/ft_strace.h build/syscall_names.h
	$(CC) $(CFLAGS) -Isrc -Ibuild -o $@ $(SRC)

build/ft_strace: $(SRC) src/ft_strace.h build/syscall_names.h
	$(CC) $(CFLAGS) $(SAN) -Isrc -Ibuild -o $@ $(SRC)

# テスト用の子は Sanitizer なしでビルドする（ASan の初期化のシステムコールが混ざると、比べる行が増えるため）。
build/progs/%: tests/progs/%.c
	@mkdir -p build/progs
	$(CC) $(CFLAGS) -o $@ $<

test: build/ft_strace $(PROGS)
	tests/run_tests.sh build/ft_strace build/progs

validate: $(PROGS)
	$(CC) $(CFLAGS) -o build/v_ft_strace tests/reference/starter/main.c
	@if tests/run_tests.sh build/v_ft_strace build/progs > build/v.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	rm -rf build ft_strace
