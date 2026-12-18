# p01-libft。make → libft.a、make test → テスト、make validate → テスト自体の確認。
include ../common.mk

NAME    := libft.a
SRCS    := $(wildcard src/*.c)
INC     := -Iinclude
TESTBIN := build/test_libft

.PHONY: all test validate examples observe clean
all: $(NAME)

# 後の課題がリンクする静的ライブラリ（サニタイザなし）。
$(NAME): $(SRCS) include/libft.h
	@mkdir -p build
	$(foreach s,$(SRCS),$(CC) $(CFLAGS) $(INC) -c $(s) -o build/$(notdir $(s:.c=.o)) &&) true
	ar rcs $@ $(patsubst src/%.c,build/%.o,$(SRCS))

test: $(SRCS) tests/test_libft.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o $(TESTBIN) tests/test_libft.c $(SRCS)
	./$(TESTBIN)

# 1) スターターのままならテストは失敗する。2) libc で作った参照の実装では、libc と比べるグループが通る。
# 参照の実装が定義しない関数はスターターの空の定義を使う（先に置いた定義が優先: --allow-multiple-definition）。
validate:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/v_starter tests/test_libft.c tests/reference/starter/*.c
	@if ./build/v_starter > build/v_starter.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi
	$(CC) $(CFLAGS) $(SAN) $(INC) -Wl,--allow-multiple-definition -o build/v_ref tests/test_libft.c tests/reference/libc_shim.c tests/reference/starter/*.c
	./build/v_ref ctype mem > build/v_ref.log 2>&1; grep -q '\[ OK \] ctype' build/v_ref.log && grep -q '\[ OK \] mem' build/v_ref.log \
	  && echo "validate: libc の参照の実装で ctype・mem のテストが通る: OK" || { cat build/v_ref.log; echo "validate: NG"; exit 1; }

# docs/memory_basics.md の実行例（番地とバイトの並びを表示する）。
examples: build/addresses
build/addresses: examples/addresses.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $< -o $@

# docs/memory_basics.md の「観測の実演」。gdb で 1 行ずつ追えるように最適化なし（-O0）でビルドする。
observe:
	@mkdir -p build
	$(CC) $(STD) $(WARN) -g -O0 $(INC) -o build/observe_memmove examples/observe_memmove.c src/mem.c
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/overflow examples/overflow.c src/mem.c
	$(CC) $(STD) $(WARN) -g -O0 -o build/which_strlen examples/which_strlen.c

clean:
	rm -rf build $(NAME)
