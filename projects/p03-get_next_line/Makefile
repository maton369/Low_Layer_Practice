# p03-get_next_line。make test → BUFFER_SIZE を変えて 4 回テスト、make validate → テスト自体の確認。
include ../common.mk

SRCS     := $(wildcard src/*.c)
LIBFT    := ../p01-libft
INC      := -Iinclude -I$(LIBFT)/include
LIBFTSRC := $(wildcard $(LIBFT)/src/*.c)
SIZES    := 1 3 42 10000000

.PHONY: all test validate examples clean
all:
	@mkdir -p build
	$(CC) $(CFLAGS) $(INC) -c $(SRCS)

# BUFFER_SIZE ごとにビルドして実行する。1 は 1 バイトずつ、10000000 は 1 回の read でファイル全体を読む。
test:
	@mkdir -p build
	@fail=0; for n in $(SIZES); do \
	  $(CC) $(CFLAGS) $(SAN) $(INC) -D BUFFER_SIZE=$$n -o build/test_gnl_$$n tests/test_gnl.c $(SRCS) $(LIBFTSRC) || exit 1; \
	  ./build/test_gnl_$$n || fail=1; \
	done; exit $$fail

# get_next_line には libc の同等品がないので、参照の実装による確認はない。スターターで失敗することだけを確かめる。
validate:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/v_starter tests/test_gnl.c tests/reference/starter/*.c
	@if ./build/v_starter > build/v_starter.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi

# docs/read_basics.md の実行例。
examples: build/reads
build/reads: examples/reads.c
	@mkdir -p build
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -rf build *.o
