# p02-ft_printf。make → libftprintf.a、make test → テスト、make validate → テスト自体の確認。
include ../common.mk

NAME     := libftprintf.a
SRCS     := $(wildcard src/*.c)
LIBFT    := ../p01-libft
INC      := -Iinclude -I$(LIBFT)/include
# テストでは libft のソースも一緒にサニタイザ付きでビルドする（libft の誤りもここで見つかる）。
LIBFTSRC := $(wildcard $(LIBFT)/src/*.c)
TESTBIN  := build/test_ft_printf

.PHONY: all test validate examples clean
all: $(NAME)

$(NAME): $(SRCS) include/ft_printf.h
	@mkdir -p build
	$(foreach s,$(SRCS),$(CC) $(CFLAGS) $(INC) -c $(s) -o build/$(notdir $(s:.c=.o)) &&) true
	ar rcs $@ $(patsubst src/%.c,build/%.o,$(SRCS))

test:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o $(TESTBIN) tests/test_ft_printf.c $(SRCS) $(LIBFTSRC)
	./$(TESTBIN)

validate:
	@mkdir -p build
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/v_starter tests/test_ft_printf.c tests/reference/starter/*.c
	@if ./build/v_starter > build/v_starter.log 2>&1; then echo "validate: NG（スターターでテストが通った）"; exit 1; else echo "validate: スターターではテストが失敗する: OK"; fi
	$(CC) $(CFLAGS) $(SAN) $(INC) -o build/v_ref tests/test_ft_printf.c tests/reference/vdprintf_shim.c
	./build/v_ref > build/v_ref.log 2>&1 && echo "validate: 参照の実装（vdprintf）でテストがすべて通る: OK" || { cat build/v_ref.log; echo "validate: NG"; exit 1; }

# docs/varargs_basics.md の実行例。書式の警告はわざと使う書式があるので外す。
examples: build/varargs
build/varargs: examples/varargs.c
	@mkdir -p build
	$(CC) $(STD) -Wall -Wextra -Wno-format -g $< -o $@

clean:
	rm -rf build $(NAME)
